// SPDX-License-Identifier: MIT
#include <node/profundus_adapter.h>
#include <coins.h>
#include <consensus/amount.h>
#include <consensus/validation.h>
#include <primitives/transaction.h>
#include <algorithm>
#include <set>
#include <memory>

namespace profundus::core_adapter {
namespace {
tx::Digest RawHash(const uint256& hash) {
    tx::Digest result{};
    std::copy(hash.begin(),hash.end(),result.begin());
    return result;
}
bool IsProtected(const CScript& script,validation::LabEncoding encoding) {
    return validation::protected_script({script.data(),script.size()},encoding);
}
validation::Result DispatchCandidate(CandidateQueue& queue,const tx::Digest& chain,
    std::span<const validation::VerificationTask> tasks) {
    using R=validation::Result;
    if(tasks.empty() || tasks.size()>tx::MAX_RECORDS) return R::local_error;
    const auto chunks=std::min(tasks.size(),MAX_CANDIDATE_CHUNKS);
    std::array<R,MAX_CANDIDATE_CHUNKS> results;
    results.fill(R::local_error);
    std::vector<CandidateCheckJob> work;
    work.reserve(chunks);
    for(std::size_t i=0;i<chunks;++i) {
        const auto begin=i*tasks.size()/chunks;
        const auto end=(i+1)*tasks.size()/chunks;
        work.push_back({&chain,tasks.subspan(begin,end-begin),&results[i]});
    }
    // All borrowed storage outlives Complete and the RAII controller.
    CCheckQueueControl<CandidateCheckJob> control(queue);
    control.Add(std::move(work));
    if(control.Complete().has_value()) return R::local_error;
    auto result=R::protected_inputs_valid;
    for(std::size_t i=0;i<chunks;++i)
        result=validation::merge_verification(result,results[i]);
    return result;
}
}
std::optional<int> CandidateCheckJob::operator()() const noexcept {
    using R=validation::Result;
    *result=R::local_error;
    try {
        pq::Provider provider;
        std::unique_ptr<secp256k1_context,decltype(&secp256k1_context_destroy)>
            classical(secp256k1_context_create(SECP256K1_CONTEXT_NONE),secp256k1_context_destroy);
        if(!classical || !provider.ready()) return std::nullopt;
        auto outcome=R::protected_inputs_valid;
        for(const auto& task:tasks)
            outcome=validation::merge_verification(outcome,
                validation::verify_task(*chain,task,classical.get(),&provider));
        *result=outcome;
    } catch(...) {
        *result=R::local_error;
    }
    // Never short-circuit the native queue on a candidate failure.
    return std::nullopt;
}
validation::Outcome CheckCandidate(const CTransaction& transaction,
    const CCoinsView& coins,const uint256& genesis,bool lab_active,
    validation::WorkBudget budget,const secp256k1_context* classical,
    const pq::Provider* provider,CandidateQueue* queue,validation::LabEncoding encoding) noexcept {
    using validation::Result;
    auto fail=[&](Result result){return validation::Outcome{result,budget.used};};
    if(transaction.IsCoinBase() || transaction.vin.empty() || transaction.vout.empty())
        return fail(Result::malformed);
    if(!validation::known_encoding(encoding) || !budget.cost_per_protected_input || budget.used>budget.limit)
        return fail(Result::local_error);
    try {
        // Candidate transcript bounds must not reject an otherwise valid
        // ordinary legacy transaction. For oversized transactions inspect
        // authenticated prevouts without copying scripts or allocating a
        // candidate transcript. Legacy input checks remain a prerequisite.
        if(transaction.vin.size()>tx::MAX_RECORDS || transaction.vout.size()>tx::MAX_RECORDS) {
            bool protected_input=false;
            for(const auto& input:transaction.vin) {
                if(input.prevout.IsNull()) return fail(Result::malformed);
                const auto coin=coins.GetCoin(input.prevout);
                if(!coin || coin->IsSpent() || !MoneyRange(coin->out.nValue))
                    return fail(Result::local_error);
                protected_input |= IsProtected(coin->out.scriptPubKey,encoding);
            }
            if(!protected_input) return fail(Result::no_protected_inputs);
            return fail(lab_active?Result::malformed:Result::inactive);
        }
        std::set<COutPoint> seen;
        std::vector<CTxOut> prevouts;
        prevouts.reserve(transaction.vin.size());
        std::uint64_t count=0;
        for(const auto& input:transaction.vin){
            if(input.prevout.IsNull() || !seen.insert(input.prevout).second)
                return fail(Result::malformed);
            // The caller promises an authenticated view after legacy input
            // availability/monetary checks. A missing, spent or out-of-range
            // coin here is a failed prerequisite, not a candidate verdict
            // about peer-supplied signatures. Defer rather than poison state.
            const auto coin=coins.GetCoin(input.prevout);
            if(!coin || coin->IsSpent() || !MoneyRange(coin->out.nValue))
                return fail(Result::local_error);
            prevouts.push_back(coin->out);
            if(IsProtected(coin->out.scriptPubKey,encoding)) ++count;
        }
        if(!count) return fail(Result::no_protected_inputs);
        if(!lab_active) return fail(Result::inactive);
        if(!tx::charge(budget.used,count,budget.cost_per_protected_input,budget.limit))
            return fail(Result::over_budget);
        std::vector<tx::Prevout> inputs;
        std::vector<tx::Output> outputs;
        std::vector<std::vector<std::uint8_t>> owned_witnesses(transaction.vin.size());
        std::vector<validation::InputAuthorization> authorizations;
        inputs.reserve(transaction.vin.size());
        outputs.reserve(transaction.vout.size());
        authorizations.reserve(transaction.vin.size());
        for(std::size_t i=0;i<transaction.vin.size();++i){
            const auto& input=transaction.vin[i];
            const auto& previous=prevouts[i];
            inputs.push_back({RawHash(input.prevout.hash.ToUint256()),input.prevout.n,
                static_cast<std::uint64_t>(previous.nValue),
                tx::Bytes(previous.scriptPubKey.data(),previous.scriptPubKey.size()),input.nSequence});
            if(IsProtected(previous.scriptPubKey,encoding)){
                const auto& stack=input.scriptWitness.stack;
                if(stack.size()!=4 || !input.scriptSig.empty()) return fail(Result::malformed);
                auto encoded=tx::encode_witness({stack[0],stack[1],stack[2],stack[3]});
                if(!encoded) return fail(Result::malformed);
                owned_witnesses[i]=std::move(*encoded);
            }
            authorizations.push_back({owned_witnesses[i],input.scriptSig.empty()});
        }
        for(const auto& output:transaction.vout){
            if(!MoneyRange(output.nValue)) return fail(Result::malformed);
            outputs.push_back({static_cast<std::uint64_t>(output.nValue),
                tx::Bytes(output.scriptPubKey.data(),output.scriptPubKey.size())});
        }
        validation::VerificationExecutor executor;
        if(queue) executor=[queue](const tx::Digest& chain,
            std::span<const validation::VerificationTask> tasks) {
                return DispatchCandidate(*queue,chain,tasks);
            };
        return validation::check_protected_inputs(lab_active,RawHash(genesis),
            transaction.version,inputs,outputs,transaction.nLockTime,authorizations,
            budget,classical,provider,executor,encoding);
    } catch(...) {
        return fail(Result::local_error);
    }
}

namespace {
template<typename State>
CandidateDisposition Transport(validation::Result result,State& state) {
    const auto disposition=ClassifyCandidate(result);
    if(!state.IsValid()) {
        // Never mutate an existing native failure or continue validation
        // merely because the candidate check was successful.
        return state.IsError()?CandidateDisposition::defer_local:
                               CandidateDisposition::reject_candidate;
    }
    if(disposition==CandidateDisposition::defer_local)
        state.Error("profundus-candidate-local-error");
    return disposition;
}
}
CandidateDisposition TransportCandidate(validation::Result result,TxValidationState& state) {
    return Transport(result,state);
}
CandidateDisposition TransportCandidate(validation::Result result,BlockValidationState& state) {
    return Transport(result,state);
}

validation::Outcome CandidateBlockSession::CheckNext(
    const CTransaction& transaction,const CCoinsView& coins,
    const uint256& genesis,bool lab_active,const secp256k1_context* classical,
    const pq::Provider* provider,CandidateQueue* queue) noexcept {
    using R=validation::Result;
    if(m_terminal) return {*m_terminal,m_budget.used};
    if(!m_budget.cost_per_protected_input) {
        m_terminal=R::local_error;
        return {*m_terminal,m_budget.used};
    }
    const auto outcome=CheckCandidate(transaction,coins,genesis,lab_active,
        m_budget,classical,provider,queue,m_encoding);
    // Fail closed on inconsistent accounting; no arithmetic reimplementation.
    if(outcome.charged<m_budget.used || outcome.charged>m_budget.limit ||
       (outcome.result==R::no_protected_inputs && outcome.charged!=m_budget.used) ||
       (outcome.result==R::protected_inputs_valid && outcome.charged==m_budget.used)) {
        m_terminal=R::local_error;
        return {*m_terminal,m_budget.used};
    }
    m_budget.used=outcome.charged;
    if(ClassifyCandidate(outcome.result)!=CandidateDisposition::continue_legacy)
        m_terminal=outcome.result;
    return outcome;
}
}
