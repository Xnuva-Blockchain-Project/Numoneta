// Copyright (c) 2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <bitcoin-build-config.h> // IWYU pragma: keep

#include <core_io.h>
#include <key_io.h>
#include <rpc/server.h>
#include <rpc/util.h>
#include <univalue.h>
#include <util/translation.h>
#include <wallet/context.h>
#include <wallet/receive.h>
#include <wallet/rpc/util.h>
#include <wallet/rpc/wallet.h>
#include <wallet/wallet.h>
#include <wallet/walletutil.h>
#ifdef NUMONETA_NATIVE_PROTECTED_CUSTODY
#include <wallet/profundus_records.h>
#include <interfaces/chain.h>
#include <node/context.h>
#include <net.h>
#include <util/signalinterrupt.h>
#include <validation.h>
#include <addresstype.h>
#include <util/strencodings.h>
#include <algorithm>
#include <limits>
#endif

#include <optional>
#include <string_view>


namespace wallet {

static const std::map<uint64_t, std::string> WALLET_FLAG_CAVEATS{
    {WALLET_FLAG_AVOID_REUSE,
     "You need to rescan the blockchain in order to correctly mark used "
     "destinations in the past. Until this is done, some destinations may "
     "be considered unused, even if the opposite is the case."},
};

static RPCHelpMan getwalletinfo()
{
    return RPCHelpMan{"getwalletinfo",
                "Returns an object containing various wallet state info.\n",
                {},
                RPCResult{
                    RPCResult::Type::OBJ, "", "",
                    {
                        {
                        {RPCResult::Type::STR, "walletname", "the wallet name"},
                        {RPCResult::Type::NUM, "walletversion", "(DEPRECATED) only related to unsupported legacy wallet, returns the latest version 169900 for backwards compatibility"},
                        {RPCResult::Type::STR, "format", "the database format (only sqlite)"},
                        {RPCResult::Type::NUM, "txcount", "the total number of transactions in the wallet"},
                        {RPCResult::Type::NUM, "keypoolsize", "how many new keys are pre-generated (only counts external keys)"},
                        {RPCResult::Type::NUM, "keypoolsize_hd_internal", /*optional=*/true, "how many new keys are pre-generated for internal use (used for change outputs, only appears if the wallet is using this feature, otherwise external keys are used)"},
                        {RPCResult::Type::NUM_TIME, "unlocked_until", /*optional=*/true, "the " + UNIX_EPOCH_TIME + " until which the wallet is unlocked for transfers, or 0 if the wallet is locked (only present for passphrase-encrypted wallets)"},
                        {RPCResult::Type::BOOL, "private_keys_enabled", "false if privatekeys are disabled for this wallet (enforced watch-only wallet)"},
                        {RPCResult::Type::BOOL, "avoid_reuse", "whether this wallet tracks clean/dirty coins in terms of reuse"},
                        {RPCResult::Type::OBJ, "scanning", "current scanning details, or false if no scan is in progress",
                        {
                            {RPCResult::Type::NUM, "duration", "elapsed seconds since scan start"},
                            {RPCResult::Type::NUM, "progress", "scanning progress percentage [0.0, 1.0]"},
                        }, /*skip_type_check=*/true},
                        {RPCResult::Type::BOOL, "descriptors", "whether this wallet uses descriptors for output script management"},
                        {RPCResult::Type::BOOL, "external_signer", "whether this wallet is configured to use an external signer such as a hardware wallet"},
                        {RPCResult::Type::BOOL, "blank", "Whether this wallet intentionally does not contain any keys, scripts, or descriptors"},
                        {RPCResult::Type::NUM_TIME, "birthtime", /*optional=*/true, "The start time for blocks scanning. It could be modified by (re)importing any descriptor with an earlier timestamp."},
                        {RPCResult::Type::ARR, "flags", "The flags currently set on the wallet",
                        {
                            {RPCResult::Type::STR, "flag", "The name of the flag"},
                        }},
                        RESULT_LAST_PROCESSED_BLOCK,
                    }},
                },
                RPCExamples{
                    HelpExampleCli("getwalletinfo", "")
            + HelpExampleRpc("getwalletinfo", "")
                },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    const std::shared_ptr<const CWallet> pwallet = GetWalletForJSONRPCRequest(request);
    if (!pwallet) return UniValue::VNULL;

    // Make sure the results are valid at least up to the most recent block
    // the user could have gotten from another RPC command prior to now
    pwallet->BlockUntilSyncedToCurrentChain();

    LOCK(pwallet->cs_wallet);

    UniValue obj(UniValue::VOBJ);

    const int latest_legacy_wallet_minversion{169900};

    size_t kpExternalSize = pwallet->KeypoolCountExternalKeys();
    obj.pushKV("walletname", pwallet->GetName());
    obj.pushKV("walletversion", latest_legacy_wallet_minversion);
    obj.pushKV("format", pwallet->GetDatabase().Format());
    obj.pushKV("txcount", pwallet->mapWallet.size());
    obj.pushKV("keypoolsize", kpExternalSize);
    obj.pushKV("keypoolsize_hd_internal", pwallet->GetKeyPoolSize() - kpExternalSize);

    if (pwallet->HasEncryptionKeys()) {
        obj.pushKV("unlocked_until", pwallet->nRelockTime);
    }
    obj.pushKV("private_keys_enabled", !pwallet->IsWalletFlagSet(WALLET_FLAG_DISABLE_PRIVATE_KEYS));
    obj.pushKV("avoid_reuse", pwallet->IsWalletFlagSet(WALLET_FLAG_AVOID_REUSE));
    if (pwallet->IsScanning()) {
        UniValue scanning(UniValue::VOBJ);
        scanning.pushKV("duration", Ticks<std::chrono::seconds>(pwallet->ScanningDuration()));
        scanning.pushKV("progress", pwallet->ScanningProgress());
        obj.pushKV("scanning", std::move(scanning));
    } else {
        obj.pushKV("scanning", false);
    }
    obj.pushKV("descriptors", pwallet->IsWalletFlagSet(WALLET_FLAG_DESCRIPTORS));
    obj.pushKV("external_signer", pwallet->IsWalletFlagSet(WALLET_FLAG_EXTERNAL_SIGNER));
    obj.pushKV("blank", pwallet->IsWalletFlagSet(WALLET_FLAG_BLANK_WALLET));
    if (int64_t birthtime = pwallet->GetBirthTime(); birthtime != UNKNOWN_TIME) {
        obj.pushKV("birthtime", birthtime);
    }

    // Push known flags
    UniValue flags(UniValue::VARR);
    uint64_t wallet_flags = pwallet->GetWalletFlags();
    for (uint64_t i = 0; i < 64; ++i) {
        uint64_t flag = uint64_t{1} << i;
        if (flag & wallet_flags) {
            if (flag & KNOWN_WALLET_FLAGS) {
                flags.push_back(WALLET_FLAG_TO_STRING.at(WalletFlags{flag}));
            } else {
                flags.push_back(strprintf("unknown_flag_%u", i));
            }
        }
    }
    obj.pushKV("flags", flags);

    AppendLastProcessedBlock(obj, *pwallet);
    return obj;
},
    };
}

static RPCHelpMan listwalletdir()
{
    return RPCHelpMan{"listwalletdir",
                "Returns a list of wallets in the wallet directory.\n",
                {},
                RPCResult{
                    RPCResult::Type::OBJ, "", "",
                    {
                        {RPCResult::Type::ARR, "wallets", "",
                        {
                            {RPCResult::Type::OBJ, "", "",
                            {
                                {RPCResult::Type::STR, "name", "The wallet name"},
                                {RPCResult::Type::ARR, "warnings", /*optional=*/true, "Warning messages, if any, related to loading the wallet.",
                                {
                                    {RPCResult::Type::STR, "", ""},
                                }},
                            }},
                        }},
                    }
                },
                RPCExamples{
                    HelpExampleCli("listwalletdir", "")
            + HelpExampleRpc("listwalletdir", "")
                },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    UniValue wallets(UniValue::VARR);
    for (const auto& [path, db_type] : ListDatabases(GetWalletDir())) {
        UniValue wallet(UniValue::VOBJ);
        wallet.pushKV("name", path.utf8string());
                UniValue warnings(UniValue::VARR);
        if (db_type == "bdb") {
            warnings.push_back("This wallet is a legacy wallet and will need to be migrated with migratewallet before it can be loaded");
        }
        wallet.pushKV("warnings", warnings);
        wallets.push_back(std::move(wallet));
    }

    UniValue result(UniValue::VOBJ);
    result.pushKV("wallets", std::move(wallets));
    return result;
},
    };
}

static RPCHelpMan listwallets()
{
    return RPCHelpMan{"listwallets",
                "Returns a list of currently loaded wallets.\n"
                "For full information on the wallet, use \"getwalletinfo\"\n",
                {},
                RPCResult{
                    RPCResult::Type::ARR, "", "",
                    {
                        {RPCResult::Type::STR, "walletname", "the wallet name"},
                    }
                },
                RPCExamples{
                    HelpExampleCli("listwallets", "")
            + HelpExampleRpc("listwallets", "")
                },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    UniValue obj(UniValue::VARR);

    WalletContext& context = EnsureWalletContext(request.context);
    for (const std::shared_ptr<CWallet>& wallet : GetWallets(context)) {
        LOCK(wallet->cs_wallet);
        obj.push_back(wallet->GetName());
    }

    return obj;
},
    };
}

static RPCHelpMan loadwallet()
{
    return RPCHelpMan{
        "loadwallet",
        "Loads a wallet from a wallet file or directory."
                "\nNote that all wallet command-line options used when starting bitcoind will be"
                "\napplied to the new wallet.\n",
                {
                    {"filename", RPCArg::Type::STR, RPCArg::Optional::NO, "The path to the directory of the wallet to be loaded, either absolute or relative to the \"wallets\" directory. The \"wallets\" directory is set by the -walletdir option and defaults to the \"wallets\" folder within the data directory."},
                    {"load_on_startup", RPCArg::Type::BOOL, RPCArg::Optional::OMITTED, "Save wallet name to persistent settings and load on startup. True to add wallet to startup list, false to remove, null to leave unchanged."},
                },
                RPCResult{
                    RPCResult::Type::OBJ, "", "",
                    {
                        {RPCResult::Type::STR, "name", "The wallet name if loaded successfully."},
                        {RPCResult::Type::ARR, "warnings", /*optional=*/true, "Warning messages, if any, related to loading the wallet.",
                        {
                            {RPCResult::Type::STR, "", ""},
                        }},
                    }
                },
                RPCExamples{
                    "\nLoad wallet from the wallet dir:\n"
                    + HelpExampleCli("loadwallet", "\"walletname\"")
                    + HelpExampleRpc("loadwallet", "\"walletname\"")
                    + "\nLoad wallet using absolute path (Unix):\n"
                    + HelpExampleCli("loadwallet", "\"/path/to/walletname/\"")
                    + HelpExampleRpc("loadwallet", "\"/path/to/walletname/\"")
                    + "\nLoad wallet using absolute path (Windows):\n"
                    + HelpExampleCli("loadwallet", "\"DriveLetter:\\path\\to\\walletname\\\"")
                    + HelpExampleRpc("loadwallet", "\"DriveLetter:\\path\\to\\walletname\\\"")
                },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    WalletContext& context = EnsureWalletContext(request.context);
    const std::string name(request.params[0].get_str());

    DatabaseOptions options;
    DatabaseStatus status;
    ReadDatabaseArgs(*context.args, options);
    options.require_existing = true;
    bilingual_str error;
    std::vector<bilingual_str> warnings;
    std::optional<bool> load_on_start = request.params[1].isNull() ? std::nullopt : std::optional<bool>(request.params[1].get_bool());

    {
        LOCK(context.wallets_mutex);
        if (std::any_of(context.wallets.begin(), context.wallets.end(), [&name](const auto& wallet) { return wallet->GetName() == name; })) {
            throw JSONRPCError(RPC_WALLET_ALREADY_LOADED, "Wallet \"" + name + "\" is already loaded.");
        }
    }

    std::shared_ptr<CWallet> const wallet = LoadWallet(context, name, load_on_start, options, status, error, warnings);

    HandleWalletError(wallet, status, error);

    UniValue obj(UniValue::VOBJ);
    obj.pushKV("name", wallet->GetName());
    PushWarnings(warnings, obj);

    return obj;
},
    };
}

static RPCHelpMan setwalletflag()
{
            std::string flags;
            for (auto& it : STRING_TO_WALLET_FLAG)
                if (it.second & MUTABLE_WALLET_FLAGS)
                    flags += (flags == "" ? "" : ", ") + it.first;

    return RPCHelpMan{
        "setwalletflag",
        "Change the state of the given wallet flag for a wallet.\n",
                {
                    {"flag", RPCArg::Type::STR, RPCArg::Optional::NO, "The name of the flag to change. Current available flags: " + flags},
                    {"value", RPCArg::Type::BOOL, RPCArg::Default{true}, "The new state."},
                },
                RPCResult{
                    RPCResult::Type::OBJ, "", "",
                    {
                        {RPCResult::Type::STR, "flag_name", "The name of the flag that was modified"},
                        {RPCResult::Type::BOOL, "flag_state", "The new state of the flag"},
                        {RPCResult::Type::STR, "warnings", /*optional=*/true, "Any warnings associated with the change"},
                    }
                },
                RPCExamples{
                    HelpExampleCli("setwalletflag", "avoid_reuse")
                  + HelpExampleRpc("setwalletflag", "\"avoid_reuse\"")
                },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    std::shared_ptr<CWallet> const pwallet = GetWalletForJSONRPCRequest(request);
    if (!pwallet) return UniValue::VNULL;

    std::string flag_str = request.params[0].get_str();
    bool value = request.params[1].isNull() || request.params[1].get_bool();

    if (!STRING_TO_WALLET_FLAG.contains(flag_str)) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, strprintf("Unknown wallet flag: %s", flag_str));
    }

    auto flag = STRING_TO_WALLET_FLAG.at(flag_str);

    if (!(flag & MUTABLE_WALLET_FLAGS)) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, strprintf("Wallet flag is immutable: %s", flag_str));
    }

    UniValue res(UniValue::VOBJ);

    if (pwallet->IsWalletFlagSet(flag) == value) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, strprintf("Wallet flag is already set to %s: %s", value ? "true" : "false", flag_str));
    }

    res.pushKV("flag_name", flag_str);
    res.pushKV("flag_state", value);

    if (value) {
        pwallet->SetWalletFlag(flag);
    } else {
        pwallet->UnsetWalletFlag(flag);
    }

    if (flag && value && WALLET_FLAG_CAVEATS.contains(flag)) {
        res.pushKV("warnings", WALLET_FLAG_CAVEATS.at(flag));
    }

    return res;
},
    };
}

static RPCHelpMan createwallet()
{
    return RPCHelpMan{
        "createwallet",
        "Creates and loads a new wallet.\n",
        {
            {"wallet_name", RPCArg::Type::STR, RPCArg::Optional::NO, "The name for the new wallet. If this is a path, the wallet will be created at the path location."},
            {"disable_private_keys", RPCArg::Type::BOOL, RPCArg::Default{false}, "Disable the possibility of private keys (only watchonlys are possible in this mode)."},
            {"blank", RPCArg::Type::BOOL, RPCArg::Default{false}, "Create a blank wallet. A blank wallet has no keys."},
            {"passphrase", RPCArg::Type::STR, RPCArg::Optional::OMITTED, "Encrypt the wallet with this passphrase."},
            {"avoid_reuse", RPCArg::Type::BOOL, RPCArg::Default{false}, "Keep track of coin reuse, and treat dirty and clean coins differently with privacy considerations in mind."},
            {"descriptors", RPCArg::Type::BOOL, RPCArg::Default{true}, "If set, must be \"true\""},
            {"load_on_startup", RPCArg::Type::BOOL, RPCArg::Optional::OMITTED, "Save wallet name to persistent settings and load on startup. True to add wallet to startup list, false to remove, null to leave unchanged."},
            {"external_signer", RPCArg::Type::BOOL, RPCArg::Default{false}, "Use an external signer such as a hardware wallet. Requires -signer to be configured. Wallet creation will fail if keys cannot be fetched. Requires disable_private_keys and descriptors set to true."},
        },
        RPCResult{
            RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::STR, "name", "The wallet name if created successfully. If the wallet was created using a full path, the wallet_name will be the full path."},
                {RPCResult::Type::ARR, "warnings", /*optional=*/true, "Warning messages, if any, related to creating and loading the wallet.",
                {
                    {RPCResult::Type::STR, "", ""},
                }},
            }
        },
        RPCExamples{
            HelpExampleCli("createwallet", "\"testwallet\"")
            + HelpExampleRpc("createwallet", "\"testwallet\"")
            + HelpExampleCliNamed("createwallet", {{"wallet_name", "descriptors"}, {"avoid_reuse", true}, {"load_on_startup", true}})
            + HelpExampleRpcNamed("createwallet", {{"wallet_name", "descriptors"}, {"avoid_reuse", true}, {"load_on_startup", true}})
        },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    WalletContext& context = EnsureWalletContext(request.context);
    uint64_t flags = 0;
    if (!request.params[1].isNull() && request.params[1].get_bool()) {
        flags |= WALLET_FLAG_DISABLE_PRIVATE_KEYS;
    }

    if (!request.params[2].isNull() && request.params[2].get_bool()) {
        flags |= WALLET_FLAG_BLANK_WALLET;
    }
    SecureString passphrase;
    passphrase.reserve(100);
    std::vector<bilingual_str> warnings;
    if (!request.params[3].isNull()) {
        passphrase = std::string_view{request.params[3].get_str()};
        if (passphrase.empty()) {
            // Empty string means unencrypted
            warnings.emplace_back(Untranslated("Empty string given as passphrase, wallet will not be encrypted."));
        }
    }

    if (!request.params[4].isNull() && request.params[4].get_bool()) {
        flags |= WALLET_FLAG_AVOID_REUSE;
    }
    flags |= WALLET_FLAG_DESCRIPTORS;
    if (!self.Arg<bool>("descriptors")) {
        throw JSONRPCError(RPC_WALLET_ERROR, "descriptors argument must be set to \"true\"; it is no longer possible to create a legacy wallet.");
    }
    if (!request.params[7].isNull() && request.params[7].get_bool()) {
#ifdef ENABLE_EXTERNAL_SIGNER
        flags |= WALLET_FLAG_EXTERNAL_SIGNER;
#else
        throw JSONRPCError(RPC_WALLET_ERROR, "Compiled without external signing support (required for external signing)");
#endif
    }

    DatabaseOptions options;
    DatabaseStatus status;
    ReadDatabaseArgs(*context.args, options);
    options.require_create = true;
    options.create_flags = flags;
    options.create_passphrase = passphrase;
    bilingual_str error;
    std::optional<bool> load_on_start = request.params[6].isNull() ? std::nullopt : std::optional<bool>(request.params[6].get_bool());
    const std::shared_ptr<CWallet> wallet = CreateWallet(context, request.params[0].get_str(), load_on_start, options, status, error, warnings);
    HandleWalletError(wallet, status, error);

    UniValue obj(UniValue::VOBJ);
    obj.pushKV("name", wallet->GetName());
    PushWarnings(warnings, obj);

    return obj;
},
    };
}

static RPCHelpMan unloadwallet()
{
    return RPCHelpMan{"unloadwallet",
                "Unloads the wallet referenced by the request endpoint or the wallet_name argument.\n"
                "If both are specified, they must be identical.",
                {
                    {"wallet_name", RPCArg::Type::STR, RPCArg::DefaultHint{"the wallet name from the RPC endpoint"}, "The name of the wallet to unload. If provided both here and in the RPC endpoint, the two must be identical."},
                    {"load_on_startup", RPCArg::Type::BOOL, RPCArg::Optional::OMITTED, "Save wallet name to persistent settings and load on startup. True to add wallet to startup list, false to remove, null to leave unchanged."},
                },
                RPCResult{RPCResult::Type::OBJ, "", "", {
                    {RPCResult::Type::ARR, "warnings", /*optional=*/true, "Warning messages, if any, related to unloading the wallet.",
                    {
                        {RPCResult::Type::STR, "", ""},
                    }},
                }},
                RPCExamples{
                    HelpExampleCli("unloadwallet", "wallet_name")
            + HelpExampleRpc("unloadwallet", "wallet_name")
                },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    const std::string wallet_name{EnsureUniqueWalletName(request, self.MaybeArg<std::string_view>("wallet_name"))};

    WalletContext& context = EnsureWalletContext(request.context);
    std::shared_ptr<CWallet> wallet = GetWallet(context, wallet_name);
    if (!wallet) {
        throw JSONRPCError(RPC_WALLET_NOT_FOUND, "Requested wallet does not exist or is not loaded");
    }

    std::vector<bilingual_str> warnings;
    {
        WalletRescanReserver reserver(*wallet);
        if (!reserver.reserve()) {
            throw JSONRPCError(RPC_WALLET_ERROR, "Wallet is currently rescanning. Abort existing rescan or wait.");
        }

        // Release the "main" shared pointer and prevent further notifications.
        // Note that any attempt to load the same wallet would fail until the wallet
        // is destroyed (see CheckUniqueFileid).
        std::optional<bool> load_on_start{self.MaybeArg<bool>("load_on_startup")};
        if (!RemoveWallet(context, wallet, load_on_start, warnings)) {
            throw JSONRPCError(RPC_MISC_ERROR, "Requested wallet already unloaded");
        }
    }

    WaitForDeleteWallet(std::move(wallet));

    UniValue result(UniValue::VOBJ);
    PushWarnings(warnings, result);

    return result;
},
    };
}

RPCHelpMan simulaterawtransaction()
{
    return RPCHelpMan{
        "simulaterawtransaction",
        "Calculate the balance change resulting in the signing and broadcasting of the given transaction(s).\n",
        {
            {"rawtxs", RPCArg::Type::ARR, RPCArg::Optional::OMITTED, "An array of hex strings of raw transactions.\n",
                {
                    {"rawtx", RPCArg::Type::STR_HEX, RPCArg::Optional::OMITTED, ""},
                },
            },
            {"options", RPCArg::Type::OBJ_NAMED_PARAMS, RPCArg::Optional::OMITTED, "",
                {
                    {"include_watchonly", RPCArg::Type::BOOL, RPCArg::Default{false}, "(DEPRECATED) No longer used"},
                },
            },
        },
        RPCResult{
            RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::STR_AMOUNT, "balance_change", "The wallet balance change (negative means decrease)."},
            }
        },
        RPCExamples{
            HelpExampleCli("simulaterawtransaction", "[\"myhex\"]")
            + HelpExampleRpc("simulaterawtransaction", "[\"myhex\"]")
        },
    [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
{
    const std::shared_ptr<const CWallet> rpc_wallet = GetWalletForJSONRPCRequest(request);
    if (!rpc_wallet) return UniValue::VNULL;
    const CWallet& wallet = *rpc_wallet;

    LOCK(wallet.cs_wallet);

    const auto& txs = request.params[0].get_array();
    CAmount changes{0};
    std::map<COutPoint, CAmount> new_utxos; // UTXO:s that were made available in transaction array
    std::set<COutPoint> spent;

    for (size_t i = 0; i < txs.size(); ++i) {
        CMutableTransaction mtx;
        if (!DecodeHexTx(mtx, txs[i].get_str(), /*try_no_witness=*/ true, /*try_witness=*/ true)) {
            throw JSONRPCError(RPC_DESERIALIZATION_ERROR, "Transaction hex string decoding failure.");
        }

        // Fetch previous transactions (inputs)
        std::map<COutPoint, Coin> coins;
        for (const CTxIn& txin : mtx.vin) {
            coins[txin.prevout]; // Create empty map entry keyed by prevout.
        }
        wallet.chain().findCoins(coins);

        // Fetch debit; we are *spending* these; if the transaction is signed and
        // broadcast, we will lose everything in these
        for (const auto& txin : mtx.vin) {
            const auto& outpoint = txin.prevout;
            if (spent.contains(outpoint)) {
                throw JSONRPCError(RPC_INVALID_PARAMETER, "Transaction(s) are spending the same output more than once");
            }
            if (new_utxos.contains(outpoint)) {
                changes -= new_utxos.at(outpoint);
                new_utxos.erase(outpoint);
            } else {
                if (coins.at(outpoint).IsSpent()) {
                    throw JSONRPCError(RPC_INVALID_PARAMETER, "One or more transaction inputs are missing or have been spent already");
                }
                changes -= wallet.GetDebit(txin);
            }
            spent.insert(outpoint);
        }

        // Iterate over outputs; we are *receiving* these, if the wallet considers
        // them "mine"; if the transaction is signed and broadcast, we will receive
        // everything in these
        // Also populate new_utxos in case these are spent in later transactions

        const auto& hash = mtx.GetHash();
        for (size_t i = 0; i < mtx.vout.size(); ++i) {
            const auto& txout = mtx.vout[i];
            bool is_mine = wallet.IsMine(txout);
            changes += new_utxos[COutPoint(hash, i)] = is_mine ? txout.nValue : 0;
        }
    }

    UniValue result(UniValue::VOBJ);
    result.pushKV("balance_change", ValueFromAmount(changes));

    return result;
}
    };
}

static RPCHelpMan migratewallet()
{
    return RPCHelpMan{
        "migratewallet",
        "Migrate the wallet to a descriptor wallet.\n"
        "A new wallet backup will need to be made.\n"
        "\nThe migration process will create a backup of the wallet before migrating. This backup\n"
        "file will be named <wallet name>-<timestamp>.legacy.bak and can be found in the directory\n"
        "for this wallet. In the event of an incorrect migration, the backup can be restored using restorewallet."
        "\nEncrypted wallets must have the passphrase provided as an argument to this call.\n"
        "\nThis RPC may take a long time to complete. Increasing the RPC client timeout is recommended.",
        {
            {"wallet_name", RPCArg::Type::STR, RPCArg::DefaultHint{"the wallet name from the RPC endpoint"}, "The name of the wallet to migrate. If provided both here and in the RPC endpoint, the two must be identical."},
            {"passphrase", RPCArg::Type::STR, RPCArg::Optional::OMITTED, "The wallet passphrase"},
        },
        RPCResult{
            RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::STR, "wallet_name", "The name of the primary migrated wallet"},
                {RPCResult::Type::STR, "watchonly_name", /*optional=*/true, "The name of the migrated wallet containing the watchonly scripts"},
                {RPCResult::Type::STR, "solvables_name", /*optional=*/true, "The name of the migrated wallet containing solvable but not watched scripts"},
                {RPCResult::Type::STR, "backup_path", "The location of the backup of the original wallet"},
            }
        },
        RPCExamples{
            HelpExampleCli("migratewallet", "")
            + HelpExampleRpc("migratewallet", "")
        },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
        {
            const std::string wallet_name{EnsureUniqueWalletName(request, self.MaybeArg<std::string_view>("wallet_name"))};

            SecureString wallet_pass;
            wallet_pass.reserve(100);
            if (!request.params[1].isNull()) {
                wallet_pass = std::string_view{request.params[1].get_str()};
            }

            WalletContext& context = EnsureWalletContext(request.context);
            util::Result<MigrationResult> res = MigrateLegacyToDescriptor(wallet_name, wallet_pass, context);
            if (!res) {
                throw JSONRPCError(RPC_WALLET_ERROR, util::ErrorString(res).original);
            }

            UniValue r{UniValue::VOBJ};
            r.pushKV("wallet_name", res->wallet_name);
            if (res->watchonly_wallet) {
                r.pushKV("watchonly_name", res->watchonly_wallet->GetName());
            }
            if (res->solvables_wallet) {
                r.pushKV("solvables_name", res->solvables_wallet->GetName());
            }
            r.pushKV("backup_path", res->backup_path.utf8string());

            return r;
        },
    };
}

RPCHelpMan gethdkeys()
{
    return RPCHelpMan{
        "gethdkeys",
        "List all BIP 32 HD keys in the wallet and which descriptors use them.\n",
        {
            {"options", RPCArg::Type::OBJ_NAMED_PARAMS, RPCArg::Optional::OMITTED, "", {
                {"active_only", RPCArg::Type::BOOL, RPCArg::Default{false}, "Show the keys for only active descriptors"},
                {"private", RPCArg::Type::BOOL, RPCArg::Default{false}, "Show private keys"}
            }},
        },
        RPCResult{RPCResult::Type::ARR, "", "", {
            {
                {RPCResult::Type::OBJ, "", "", {
                    {RPCResult::Type::STR, "xpub", "The extended public key"},
                    {RPCResult::Type::BOOL, "has_private", "Whether the wallet has the private key for this xpub"},
                    {RPCResult::Type::STR, "xprv", /*optional=*/true, "The extended private key if \"private\" is true"},
                    {RPCResult::Type::ARR, "descriptors", "Array of descriptor objects that use this HD key",
                    {
                        {RPCResult::Type::OBJ, "", "", {
                            {RPCResult::Type::STR, "desc", "Descriptor string representation"},
                            {RPCResult::Type::BOOL, "active", "Whether this descriptor is currently used to generate new addresses"},
                        }},
                    }},
                }},
            }
        }},
        RPCExamples{
            HelpExampleCli("gethdkeys", "") + HelpExampleRpc("gethdkeys", "")
            + HelpExampleCliNamed("gethdkeys", {{"active_only", "true"}, {"private", "true"}}) + HelpExampleRpcNamed("gethdkeys", {{"active_only", "true"}, {"private", "true"}})
        },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
        {
            const std::shared_ptr<const CWallet> wallet = GetWalletForJSONRPCRequest(request);
            if (!wallet) return UniValue::VNULL;

            LOCK(wallet->cs_wallet);

            UniValue options{request.params[0].isNull() ? UniValue::VOBJ : request.params[0]};
            const bool active_only{options.exists("active_only") ? options["active_only"].get_bool() : false};
            const bool priv{options.exists("private") ? options["private"].get_bool() : false};
            if (priv) {
                EnsureWalletIsUnlocked(*wallet);
            }


            std::set<ScriptPubKeyMan*> spkms;
            if (active_only) {
                spkms = wallet->GetActiveScriptPubKeyMans();
            } else {
                spkms = wallet->GetAllScriptPubKeyMans();
            }

            std::map<CExtPubKey, std::set<std::tuple<std::string, bool, bool>>> wallet_xpubs;
            std::map<CExtPubKey, CExtKey> wallet_xprvs;
            for (auto* spkm : spkms) {
                auto* desc_spkm{dynamic_cast<DescriptorScriptPubKeyMan*>(spkm)};
                CHECK_NONFATAL(desc_spkm);
                LOCK(desc_spkm->cs_desc_man);
                WalletDescriptor w_desc = desc_spkm->GetWalletDescriptor();

                // Retrieve the pubkeys from the descriptor
                std::set<CPubKey> desc_pubkeys;
                std::set<CExtPubKey> desc_xpubs;
                w_desc.descriptor->GetPubKeys(desc_pubkeys, desc_xpubs);
                for (const CExtPubKey& xpub : desc_xpubs) {
                    std::string desc_str;
                    bool ok = desc_spkm->GetDescriptorString(desc_str, false);
                    CHECK_NONFATAL(ok);
                    wallet_xpubs[xpub].emplace(desc_str, wallet->IsActiveScriptPubKeyMan(*spkm), desc_spkm->HasPrivKey(xpub.pubkey.GetID()));
                    if (std::optional<CKey> key = priv ? desc_spkm->GetKey(xpub.pubkey.GetID()) : std::nullopt) {
                        wallet_xprvs[xpub] = CExtKey(xpub, *key);
                    }
                }
            }

            UniValue response(UniValue::VARR);
            for (const auto& [xpub, descs] : wallet_xpubs) {
                bool has_xprv = false;
                UniValue descriptors(UniValue::VARR);
                for (const auto& [desc, active, has_priv] : descs) {
                    UniValue d(UniValue::VOBJ);
                    d.pushKV("desc", desc);
                    d.pushKV("active", active);
                    has_xprv |= has_priv;

                    descriptors.push_back(std::move(d));
                }
                UniValue xpub_info(UniValue::VOBJ);
                xpub_info.pushKV("xpub", EncodeExtPubKey(xpub));
                xpub_info.pushKV("has_private", has_xprv);
                if (priv) {
                    xpub_info.pushKV("xprv", EncodeExtKey(wallet_xprvs.at(xpub)));
                }
                xpub_info.pushKV("descriptors", std::move(descriptors));

                response.push_back(std::move(xpub_info));
            }

            return response;
        },
    };
}

static RPCHelpMan createwalletdescriptor()
{
    return RPCHelpMan{"createwalletdescriptor",
        "Creates the wallet's descriptor for the given address type. "
        "The address type must be one that the wallet does not already have a descriptor for."
        + HELP_REQUIRING_PASSPHRASE,
        {
            {"type", RPCArg::Type::STR, RPCArg::Optional::NO, "The address type the descriptor will produce. Options are " + FormatAllOutputTypes() + "."},
            {"options", RPCArg::Type::OBJ_NAMED_PARAMS, RPCArg::Optional::OMITTED, "", {
                {"internal", RPCArg::Type::BOOL, RPCArg::DefaultHint{"Both external and internal will be generated unless this parameter is specified"}, "Whether to only make one descriptor that is internal (if parameter is true) or external (if parameter is false)"},
                {"hdkey", RPCArg::Type::STR, RPCArg::DefaultHint{"The HD key used by all other active descriptors"}, "The HD key that the wallet knows the private key of, listed using 'gethdkeys', to use for this descriptor's key"},
            }},
        },
        RPCResult{
            RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::ARR, "descs", "The public descriptors that were added to the wallet",
                    {{RPCResult::Type::STR, "", ""}}
                }
            },
        },
        RPCExamples{
            HelpExampleCli("createwalletdescriptor", "bech32m")
            + HelpExampleRpc("createwalletdescriptor", "bech32m")
        },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
        {
            std::shared_ptr<CWallet> const pwallet = GetWalletForJSONRPCRequest(request);
            if (!pwallet) return UniValue::VNULL;

            std::optional<OutputType> output_type = ParseOutputType(request.params[0].get_str());
            if (!output_type) {
                throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, strprintf("Unknown address type '%s'", request.params[0].get_str()));
            }

            UniValue options{request.params[1].isNull() ? UniValue::VOBJ : request.params[1]};
            UniValue internal_only{options["internal"]};
            UniValue hdkey{options["hdkey"]};

            std::vector<bool> internals;
            if (internal_only.isNull()) {
                internals.push_back(false);
                internals.push_back(true);
            } else {
                internals.push_back(internal_only.get_bool());
            }

            LOCK(pwallet->cs_wallet);
            EnsureWalletIsUnlocked(*pwallet);

            CExtPubKey xpub;
            if (hdkey.isNull()) {
                std::set<CExtPubKey> active_xpubs = pwallet->GetActiveHDPubKeys();
                if (active_xpubs.size() != 1) {
                    throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, "Unable to determine which HD key to use from active descriptors. Please specify with 'hdkey'");
                }
                xpub = *active_xpubs.begin();
            } else {
                xpub = DecodeExtPubKey(hdkey.get_str());
                if (!xpub.pubkey.IsValid()) {
                    throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, "Unable to parse HD key. Please provide a valid xpub");
                }
            }

            std::optional<CKey> key = pwallet->GetKey(xpub.pubkey.GetID());
            if (!key) {
                throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, strprintf("Private key for %s is not known", EncodeExtPubKey(xpub)));
            }
            CExtKey active_hdkey(xpub, *key);

            std::vector<std::reference_wrapper<DescriptorScriptPubKeyMan>> spkms;
            WalletBatch batch{pwallet->GetDatabase()};
            for (bool internal : internals) {
                WalletDescriptor w_desc = GenerateWalletDescriptor(xpub, *output_type, internal);
                uint256 w_id = DescriptorID(*w_desc.descriptor);
                if (!pwallet->GetScriptPubKeyMan(w_id)) {
                    spkms.emplace_back(pwallet->SetupDescriptorScriptPubKeyMan(batch, active_hdkey, *output_type, internal));
                }
            }
            if (spkms.empty()) {
                throw JSONRPCError(RPC_WALLET_ERROR, "Descriptor already exists");
            }

            // Fetch each descspkm from the wallet in order to get the descriptor strings
            UniValue descs{UniValue::VARR};
            for (const auto& spkm : spkms) {
                std::string desc_str;
                bool ok = spkm.get().GetDescriptorString(desc_str, false);
                CHECK_NONFATAL(ok);
                descs.push_back(desc_str);
            }
            UniValue out{UniValue::VOBJ};
            out.pushKV("descs", std::move(descs));
            return out;
        }
    };
}

// addresses
RPCHelpMan getaddressinfo();
RPCHelpMan getnewaddress();
RPCHelpMan getrawchangeaddress();
RPCHelpMan setlabel();
RPCHelpMan listaddressgroupings();
RPCHelpMan keypoolrefill();
RPCHelpMan getaddressesbylabel();
RPCHelpMan listlabels();
#ifdef ENABLE_EXTERNAL_SIGNER
RPCHelpMan walletdisplayaddress();
#endif // ENABLE_EXTERNAL_SIGNER

// backup
RPCHelpMan importprunedfunds();
RPCHelpMan removeprunedfunds();
RPCHelpMan importdescriptors();
RPCHelpMan listdescriptors();
RPCHelpMan backupwallet();
RPCHelpMan restorewallet();

// coins
RPCHelpMan getreceivedbyaddress();
RPCHelpMan getreceivedbylabel();
RPCHelpMan getbalance();
RPCHelpMan lockunspent();
RPCHelpMan listlockunspent();
RPCHelpMan getbalances();
RPCHelpMan listunspent();

// encryption
RPCHelpMan walletpassphrase();
RPCHelpMan walletpassphrasechange();
RPCHelpMan walletlock();
RPCHelpMan encryptwallet();

// spend
RPCHelpMan sendtoaddress();
RPCHelpMan sendmany();
RPCHelpMan fundrawtransaction();
RPCHelpMan bumpfee();
RPCHelpMan psbtbumpfee();
RPCHelpMan send();
RPCHelpMan sendall();
RPCHelpMan walletprocesspsbt();
RPCHelpMan walletcreatefundedpsbt();
RPCHelpMan signrawtransactionwithwallet();

// signmessage
RPCHelpMan signmessage();

// transactions
RPCHelpMan listreceivedbyaddress();
RPCHelpMan listreceivedbylabel();
RPCHelpMan listtransactions();
RPCHelpMan listsinceblock();
RPCHelpMan gettransaction();
RPCHelpMan abandontransaction();
RPCHelpMan rescanblockchain();
RPCHelpMan abortrescan();

// Stable read-only capability contract for the shared wallet GUI.
static RPCHelpMan getprotectedwalletstatus()
{
    return RPCHelpMan{"getprotectedwalletstatus",
        "Report availability of native protected wallet operations. A held feature never implies spendable funds.",
        {},
        RPCResult{RPCResult::Type::OBJ,"","Protected wallet capability",{
            {RPCResult::Type::BOOL,"available","Native protected custody available"},
            {RPCResult::Type::BOOL,"receiving_enabled","Protected receiving permitted"},
            {RPCResult::Type::BOOL,"spending_enabled","Protected spending permitted"},
            {RPCResult::Type::BOOL,"consensus_and_format_ready","Native consensus and wallet format readiness"},
            {RPCResult::Type::STR,"reason","Availability explanation"}}},
        RPCExamples{HelpExampleCli("getprotectedwalletstatus","")},
        [&](const RPCHelpMan&,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            UniValue result(UniValue::VOBJ);
            bool consensus_ready=false;
#ifdef NUMONETA_NATIVE_PROTECTED_CUSTODY
            if (owner->HaveChain()) {
                const auto* node=owner->chain().context();
                if (node && node->chainman)
                    consensus_ready=profundus::wallet_native::CustodyAvailable(*node->chainman);
            }
#endif
            result.pushKV("available",consensus_ready);
            result.pushKV("receiving_enabled",consensus_ready);
            result.pushKV("spending_enabled",consensus_ready);
            result.pushKV("consensus_and_format_ready",consensus_ready);
            result.pushKV("reason",consensus_ready ?
                "Active synchronized Shield; each operation still requires verified wallet ownership and unlock" :
                "Native protected custody format or forward activation is held");
            return result;
        }};
}

#ifdef NUMONETA_NATIVE_PROTECTED_CUSTODY
static ChainstateManager& ProtectedProductionManager(CWallet& owner)
{
    if (!owner.HaveChain()) throw JSONRPCError(RPC_WALLET_ERROR,"Attached local wallet required");
    auto* node=owner.chain().context();
    if (!node || !node->chainman ||
        !profundus::wallet_native::CustodyAvailable(*node->chainman))
        throw JSONRPCError(RPC_MISC_ERROR,"Numoneta Quantum Shield custody activation held");
    return *node->chainman;
}
static RPCHelpMan getprotectedaddress()
{
    return RPCHelpMan{"getprotectedaddress",
        "Create or recover this wallet's single encrypted protected receiving record. Back up the wallet after creation. Available only under the active Numoneta Shield policy.",
        {{"create",RPCArg::Type::BOOL,RPCArg::Optional::NO,"Explicitly create a new record; false recovers the existing record"}},
        RPCResult{RPCResult::Type::STR,"","Network-specific protected receiving address (reused for this record)"},
        RPCExamples{HelpExampleCli("getprotectedaddress","true")},
        [&](const RPCHelpMan& self,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            auto& manager=ProtectedProductionManager(*owner);
            const auto pair=profundus::wallet_native::GetProtectedRecord(manager,*owner,self.Arg<bool>("create"));
            if (!pair) throw JSONRPCError(RPC_WALLET_ERROR,"Protected record unavailable; unlocked encrypted local descriptor wallet required");
            const std::vector<unsigned char> commitment(pair->commitment.begin(),pair->commitment.end());
            const CTxDestination destination=WitnessUnknown{2,commitment};
            const auto address=EncodeDestination(destination);
            if (address.empty() || GetScriptForDestination(DecodeDestination(address))!=(CScript()<<OP_2<<commitment))
                throw JSONRPCError(RPC_INTERNAL_ERROR,"Protected address roundtrip failed");
            return address;
        }};
}
static RPCHelpMan createprotectedpayment()
{
    return RPCHelpMan{"createprotectedpayment",
        "Construct an unsigned payment from explicitly selected protected outputs, returning any change to the same protected record. Does not sign or broadcast. Preview and approve the exact transaction before signing.",
        {{"outputs",RPCArg::Type::ARR,RPCArg::Optional::NO,"Distinct protected outpoints",{
            {"output",RPCArg::Type::OBJ,RPCArg::Optional::OMITTED,"Outpoint",{
                {"txid",RPCArg::Type::STR_HEX,RPCArg::Optional::NO,"Transaction ID"},
                {"vout",RPCArg::Type::NUM,RPCArg::Optional::NO,"Output index"}}}}},
         {"address",RPCArg::Type::STR,RPCArg::Optional::NO,"Recipient address"},
         {"amount",RPCArg::Type::AMOUNT,RPCArg::Optional::NO,"Exact recipient amount"},
         {"fee",RPCArg::Type::AMOUNT,RPCArg::Optional::NO,"Exact total fee"}},
        RPCResult{RPCResult::Type::STR_HEX,"","Unsigned transaction"},
        RPCExamples{HelpExampleCli("createprotectedpayment","'[]' address 1 0.001")},
        [&](const RPCHelpMan&,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            auto& manager=ProtectedProductionManager(*owner);
            const auto& entries=request.params[0].getValues();
            const auto& shield=manager.GetConsensus().numoneta_shield;
            if (!shield.Valid() || entries.empty() ||
                entries.size()>profundus::tx::MAX_RECORDS ||
                entries.size()>shield.block_limit/shield.protected_cost)
                throw JSONRPCError(RPC_INVALID_PARAMETER,"Protected input count exceeds the active Shield authorization budget");
            std::vector<COutPoint> points;
            for (const auto& entry:entries) {
                const auto txid=Txid::FromUint256(ParseHashV(entry["txid"],"txid"));
                const auto n=entry["vout"].getInt<int64_t>();
                if (n<0 || n>std::numeric_limits<uint32_t>::max())
                    throw JSONRPCError(RPC_INVALID_PARAMETER,"Invalid output index");
                points.emplace_back(txid,static_cast<uint32_t>(n));
            }
            const auto destination=DecodeDestination(request.params[1].get_str());
            if (!IsValidDestination(destination)) throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY,"Invalid recipient address");
            const auto payment=profundus::wallet_native::BuildProtectedPayment(manager,*owner,points,
                GetScriptForDestination(destination),AmountFromValue(request.params[2]),AmountFromValue(request.params[3]));
            if (!payment) throw JSONRPCError(RPC_WALLET_ERROR,"Protected payment construction failed");
            return EncodeHexTx(CTransaction(*payment));
        }};
}

static CMutableTransaction DecodeProtectedUnsigned(const JSONRPCRequest& request)
{
    CMutableTransaction tx;
    if (!DecodeHexTx(tx,request.params[0].get_str(),true,true))
        throw JSONRPCError(RPC_DESERIALIZATION_ERROR,"Invalid unsigned protected transaction");
    return tx;
}

static RPCHelpMan previewprotectedspend()
{
    const std::string method="previewprotectedspend";
    return RPCHelpMan{method,
        "Preview an explicit unsigned protected spend. No signing or broadcast.",
        {{"hex",RPCArg::Type::STR_HEX,RPCArg::Optional::NO,"Unsigned transaction"}},
        RPCResult{RPCResult::Type::OBJ,"","Approval data",{
            {RPCResult::Type::STR_HEX,"tip","Authenticated active tip"},
            {RPCResult::Type::STR_HEX,"digest","Exact transaction commitment in byte order"},
            {RPCResult::Type::STR_AMOUNT,"fee","Exact input minus output value"}}},
        RPCExamples{HelpExampleCli(method,"hex")},
        [](const RPCHelpMan&,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            auto& manager=ProtectedProductionManager(*owner);
            const auto preview=profundus::wallet_native::PreviewSpend(manager,*owner,
                CTransaction(DecodeProtectedUnsigned(request)));
            if (!preview) throw JSONRPCError(RPC_WALLET_ERROR,"Protected spend preview unavailable");
            UniValue result(UniValue::VOBJ);
            result.pushKV("tip",preview->tip.GetHex());
            result.pushKV("digest",HexStr(preview->transaction_digest));
            result.pushKV("fee",ValueFromAmount(preview->fee));
            return result;
        }};
}

static RPCHelpMan signprotectedspend()
{
    const std::string method="signprotectedspend";
    return RPCHelpMan{method,
        "Approve the exact preview and fee cap, dual-sign and test native admission without broadcast.",
        {{"hex",RPCArg::Type::STR_HEX,RPCArg::Optional::NO,"Exact unsigned transaction"},
         {"tip",RPCArg::Type::STR_HEX,RPCArg::Optional::NO,"Preview tip"},
         {"digest",RPCArg::Type::STR_HEX,RPCArg::Optional::NO,"Preview commitment"},
         {"max_fee",RPCArg::Type::AMOUNT,RPCArg::Optional::NO,"Explicit maximum total fee"}},
        RPCResult{RPCResult::Type::OBJ,"","Fully signed candidate",{
            {RPCResult::Type::STR_HEX,"hex","Signed transaction"},
            {RPCResult::Type::STR_HEX,"txid","Transaction identifier"}}},
        RPCExamples{HelpExampleCli(method,"hex tip digest 0.001")},
        [](const RPCHelpMan&,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            auto& manager=ProtectedProductionManager(*owner);
            const auto tip=ParseHashV(request.params[1],"tip");
            const auto bytes=ParseHexV(request.params[2],"digest");
            profundus::tx::Digest digest{};
            if(bytes.size()!=digest.size()) throw JSONRPCError(RPC_INVALID_PARAMETER,"Invalid preview digest");
            std::copy(bytes.begin(),bytes.end(),digest.begin());
            const auto fee=AmountFromValue(request.params[3]);
            LOCK(cs_main);
            const auto candidate=profundus::wallet_native::SignSpend(manager,*owner,
                CTransaction(DecodeProtectedUnsigned(request)),tip,digest,fee);
            if (!candidate) throw JSONRPCError(RPC_WALLET_ERROR,"Protected spend approval, fee, ownership or signing check failed");
            auto tx=MakeTransactionRef(*candidate);
            const auto admission=manager.ProcessTransaction(tx,true);
            if (admission.m_result_type!=MempoolAcceptResult::ResultType::VALID)
                throw JSONRPCError(RPC_VERIFY_REJECTED,admission.m_state.ToString());
            UniValue result(UniValue::VOBJ);
            result.pushKV("hex",EncodeHexTx(*tx));
            result.pushKV("txid",tx->GetHash().ToString());
            return result;
        }};
}

static RPCHelpMan getprotectedwallet()
{
    return RPCHelpMan{"getprotectedwallet",
        "Return verified protected wallet inventory, separately from ordinary balances. Immature coinbase outputs remain held; mature outputs follow native maturity.",
        {},
        RPCResult{RPCResult::Type::OBJ,"","Protected inventory",{
            {RPCResult::Type::STR_HEX,"tip","Active tip"},
            {RPCResult::Type::STR_AMOUNT,"available_verified","Verified payment funds"},
            {RPCResult::Type::STR_AMOUNT,"confirmed_reserved","Reserved funds"},
            {RPCResult::Type::STR_AMOUNT,"confirmed_coinbase_held","Coinbase funds held from payment"},
            {RPCResult::Type::STR_AMOUNT,"pending_incoming","Pending funds"},
            {RPCResult::Type::NUM,"tracked_outputs","Tracked historical outputs"},
            {RPCResult::Type::STR,"coverage","Historical scan coverage"},
            {RPCResult::Type::NUM,"max_payment_inputs","Active Shield input budget"},
            {RPCResult::Type::STR_AMOUNT,"eligible_amount","Mature unreserved consensus stake weight; subset of available funds"},
            {RPCResult::Type::NUM,"eligible_outputs","Mature unreserved protected stake outpoints"},
            {RPCResult::Type::ARR,"spendable","Verified payment inputs",{
                {RPCResult::Type::OBJ,"","Outpoint",{
                    {RPCResult::Type::STR_HEX,"txid","Transaction identifier"},
                    {RPCResult::Type::NUM,"vout","Output index"},
                    {RPCResult::Type::STR_AMOUNT,"amount","Available value"}}}}}}},
        RPCExamples{HelpExampleCli("getprotectedwallet","")},
        [](const RPCHelpMan&,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            auto& manager=ProtectedProductionManager(*owner);
            owner->BlockUntilSyncedToCurrentChain();
            const auto inventory=profundus::wallet_native::InspectTracked(manager,*owner);
            if (!inventory) throw JSONRPCError(RPC_WALLET_ERROR,"Verified protected inventory unavailable");
            const auto& balance=inventory->balance;
            UniValue out(UniValue::VOBJ), spendable(UniValue::VARR);
            out.pushKV("tip",balance.tip.GetHex());
            out.pushKV("available_verified",ValueFromAmount(balance.available_verified));
            out.pushKV("confirmed_reserved",ValueFromAmount(balance.confirmed_reserved));
            out.pushKV("confirmed_coinbase_held",ValueFromAmount(balance.confirmed_coinbase_held));
            out.pushKV("pending_incoming",ValueFromAmount(balance.pending_incoming));
            out.pushKV("tracked_outputs",static_cast<uint64_t>(inventory->tracked_outputs));
            out.pushKV("coverage",inventory->full_rescan_covered?"full-rescan":"unreconciled");
            for(const auto& [point,amount]:inventory->spendable) {
                UniValue item(UniValue::VOBJ);
                item.pushKV("txid",point.hash.ToString());
                item.pushKV("vout",point.n);
                item.pushKV("amount",ValueFromAmount(amount));
                spendable.push_back(item);
            }
            const auto& shield=manager.GetConsensus().numoneta_shield;
            out.pushKV("max_payment_inputs",shield.Valid()?
                std::min<uint64_t>(shield.block_limit/shield.protected_cost,profundus::tx::MAX_RECORDS):0);
            out.pushKV("spendable",spendable);
            out.pushKV("eligible_amount",ValueFromAmount(inventory->eligible_amount));
            out.pushKV("eligible_outputs",static_cast<uint64_t>(inventory->eligible.size()));
            return out;
        }};
}
// Explicit bounded current-slot production. No future timestamp search.
static RPCHelpMan stakeprotected()
{
    return RPCHelpMan{"stakeprotected",
        "Attempt one current-slot protected stake using up to 16 mature wallet outputs. Requires an unlocked encrypted local wallet and a synchronized connected node. Returns null if no eligible kernel wins.",
        {},
        {RPCResult{RPCResult::Type::NONE,"","No current-slot stake"},
         RPCResult{RPCResult::Type::STR_HEX,"","Accepted active-chain stake block hash"}},
        RPCExamples{HelpExampleCli("stakeprotected","")},
        [](const RPCHelpMan&,const JSONRPCRequest& request)->UniValue {
            auto owner=GetWalletForJSONRPCRequest(request);
            if (!owner) return UniValue::VNULL;
            auto& manager=ProtectedProductionManager(*owner);
            auto* node=owner->chain().context();
            const auto online=[&] {
                return node && node->connman && node->connman->GetNetworkActive() &&
                    node->exit_status.load()==EXIT_SUCCESS &&
                    !(node->shutdown_signal && *node->shutdown_signal) && !manager.m_interrupt;
            };
            if (!online() || node->connman->GetNodeCount(ConnectionDirection::Both)==0)
                throw JSONRPCError(RPC_CLIENT_NOT_CONNECTED,"Protected staking requires an active peer");
            owner->BlockUntilSyncedToCurrentChain();
            const auto inventory=profundus::wallet_native::InspectTracked(manager,*owner);
            if (!inventory || !inventory->full_rescan_covered)
                throw JSONRPCError(RPC_WALLET_ERROR,"Protected staking requires reconciled wallet inventory");
            {
                LOCK(owner->cs_wallet);
                if (owner->IsLocked()) throw JSONRPCError(RPC_WALLET_UNLOCK_NEEDED,"Unlock the protected wallet before staking");
            }
            const size_t count=std::min<size_t>(16,inventory->eligible.size());
            for (size_t i=0;i<count;++i) {
                if (!online()) return UniValue::VNULL;
                const auto& point=inventory->eligible[i];
                auto candidate=profundus::wallet_native::BuildStakeCandidate(manager,*owner,point);
                if (!candidate) continue;
                if (candidate->hashPrevBlock!=inventory->balance.tip) return UniValue::VNULL;
                const auto hash=candidate->GetHash();
                const auto parent=candidate->hashPrevBlock;
                const auto admission=[&] {
                    AssertLockHeld(cs_main);
                    if (!online() || manager.IsInitialBlockDownload() || manager.m_blockman.LoadingBlocks() ||
                        !manager.ActiveTip() || manager.ActiveTip()->GetBlockHash()!=parent ||
                        manager.ActiveTip()!=manager.m_best_header) return false;
                    TRY_LOCK(owner->cs_wallet,wallet_lock);
                    if (!wallet_lock || owner->IsLocked() || owner->IsScanning() ||
                        owner->GetLastBlockHash()!=parent || owner->IsLockedCoin(point)) return false;
                    auto* pool=manager.ActiveChainstate().GetMempool();
                    if (!pool) return false;
                    LOCK(pool->cs);
                    return !pool->GetConflictTx(point);
                };
                if (!online() || node->connman->GetNodeCount(ConnectionDirection::Both)==0) return UniValue::VNULL;
                if (!manager.ProcessNewBlock(std::make_shared<const CBlock>(std::move(*candidate)),
                        true,true,nullptr,admission))
                    throw JSONRPCError(RPC_VERIFY_REJECTED,"Protected stake not admitted or permission expired");
                LOCK(cs_main);
                const auto* accepted=manager.m_blockman.LookupBlockIndex(hash);
                if (!accepted || !manager.ActiveChain().Contains(accepted) ||
                    !accepted->IsValid(BLOCK_VALID_SCRIPTS))
                    return UniValue::VNULL;
                return hash.GetHex();
            }
            return UniValue::VNULL;
        }};
}
#endif

std::span<const CRPCCommand> GetWalletRPCCommands()
{
    static const CRPCCommand commands[]{
        {"rawtransactions", &fundrawtransaction},
        {"wallet", &abandontransaction},
        {"wallet", &abortrescan},
        {"wallet", &backupwallet},
        {"wallet", &bumpfee},
        {"wallet", &psbtbumpfee},
        {"wallet", &createwallet},
        {"wallet", &createwalletdescriptor},
        {"wallet", &restorewallet},
        {"wallet", &encryptwallet},
        {"wallet", &getaddressesbylabel},
        {"wallet", &getaddressinfo},
        {"wallet", &getbalance},
        {"wallet", &gethdkeys},
        {"wallet", &getnewaddress},
        {"wallet", &getrawchangeaddress},
        {"wallet", &getreceivedbyaddress},
        {"wallet", &getreceivedbylabel},
        {"wallet", &gettransaction},
        {"wallet", &getbalances},
        {"wallet", &getwalletinfo},
        {"wallet", &getprotectedwalletstatus},
#ifdef NUMONETA_NATIVE_PROTECTED_CUSTODY
        {"wallet", &getprotectedaddress},
        {"wallet", &createprotectedpayment},
        {"wallet", &previewprotectedspend},
        {"wallet", &signprotectedspend},
        {"wallet", &getprotectedwallet},
        {"wallet", &stakeprotected},
#endif
        {"wallet", &importdescriptors},
        {"wallet", &importprunedfunds},
        {"wallet", &keypoolrefill},
        {"wallet", &listaddressgroupings},
        {"wallet", &listdescriptors},
        {"wallet", &listlabels},
        {"wallet", &listlockunspent},
        {"wallet", &listreceivedbyaddress},
        {"wallet", &listreceivedbylabel},
        {"wallet", &listsinceblock},
        {"wallet", &listtransactions},
        {"wallet", &listunspent},
        {"wallet", &listwalletdir},
        {"wallet", &listwallets},
        {"wallet", &loadwallet},
        {"wallet", &lockunspent},
        {"wallet", &migratewallet},
        {"wallet", &removeprunedfunds},
        {"wallet", &rescanblockchain},
        {"wallet", &send},
        {"wallet", &sendmany},
        {"wallet", &sendtoaddress},
        {"wallet", &setlabel},
        {"wallet", &setwalletflag},
        {"wallet", &signmessage},
        {"wallet", &signrawtransactionwithwallet},
        {"wallet", &simulaterawtransaction},
        {"wallet", &sendall},
        {"wallet", &unloadwallet},
        {"wallet", &walletcreatefundedpsbt},
#ifdef ENABLE_EXTERNAL_SIGNER
        {"wallet", &walletdisplayaddress},
#endif // ENABLE_EXTERNAL_SIGNER
        {"wallet", &walletlock},
        {"wallet", &walletpassphrase},
        {"wallet", &walletpassphrasechange},
        {"wallet", &walletprocesspsbt},
    };
    return commands;
}
} // namespace wallet
