// SPDX-License-Identifier: MIT
#ifndef NUMONETA_REPLAY_EVIDENCE_H
#define NUMONETA_REPLAY_EVIDENCE_H
class ChainstateManager;
namespace numoneta {
bool ReportHistoricalReplay(ChainstateManager& chainman, bool genesis_only);
}
#endif
