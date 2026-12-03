// Copyright (c) 2026 Xnuva Blockchain Project
// Experimental compatibility adapter; not linked into production validation.
#ifndef BITCOIN_XNUVA_SHARED_RANDOMX_ADAPTER_H
#define BITCOIN_XNUVA_SHARED_RANDOMX_ADAPTER_H

#include <primitives/block.h>
#include <streams.h>
#include <uint256.h>
#include <xnuva/randomx_context.h>
#include <xnuva_randomx/engine.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>

namespace xnuva::shared_adapter {

class LightContext final
{
    using Engine = randomx_foundation::LightHasher;
    std::unique_ptr<Engine> m_engine;

public:
    explicit LightContext(const RandomXSeed& seed,
                          randomx_foundation::LightMode mode,
                          std::size_t workers = 1)
    {
        const auto bytes = std::as_bytes(std::span{
            seed.block_id.data(), seed.block_id.size()});
        try {
            m_engine = std::make_unique<Engine>(bytes, mode, workers);
        } catch (const randomx_foundation::ResourceError& e) {
            throw RandomXResourceError(e.what());
        } catch (const std::bad_alloc&) {
            throw RandomXResourceError("Shared RandomX allocation failed");
        }
    }

    [[nodiscard]] uint256 HashHeader(const CBlockHeader& header,
                                     std::size_t worker = 0) const
    {
        DataStream stream{};
        stream << header;
        if (stream.size() != 80) {
            throw std::runtime_error("Shared RandomX header must be 80 bytes");
        }
        try {
            const auto digest = m_engine->Hash80ByteHeaderForWorker(
                worker, std::span<const std::byte>{stream.data(), stream.size()});
            uint256 result;
            // Copy raw bytes, not display-order hexadecimal.
            std::copy(digest.begin(), digest.end(), result.begin());
            return result;
        } catch (const randomx_foundation::ResourceError& e) {
            throw RandomXResourceError(e.what());
        } catch (const std::bad_alloc&) {
            throw RandomXResourceError("Shared RandomX hashing allocation failed");
        }
    }

    [[nodiscard]] uint256 Hash(std::span<const std::byte> input) const
    {
        try {
            const auto digest = m_engine->Hash(input);
            uint256 result;
            std::copy(digest.begin(), digest.end(), result.begin());
            return result;
        } catch (const randomx_foundation::ResourceError& e) {
            throw RandomXResourceError(e.what());
        } catch (const std::bad_alloc&) {
            throw RandomXResourceError("Shared RandomX hashing allocation failed");
        }
    }

    [[nodiscard]] randomx_foundation::LightMode ActiveMode() const noexcept
    {
        return m_engine->ActiveMode();
    }
};

} // namespace xnuva::shared_adapter
#endif
