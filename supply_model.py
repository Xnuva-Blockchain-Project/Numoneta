"""Offline monetary envelope research only; NOT consensus code.

All inputs must be exact integers in the same base unit. Issued supply must
come from a separate historical issuance audit, not a UTXO balance or an
assumption about the block-one allocation.
"""

def mining_headroom(cap: int, issued: int) -> int:
    """Maximum additional issuance under a hypothetical cumulative cap."""
    if type(cap) is not int or type(issued) is not int:
        raise TypeError("cap and issued must be exact integers")
    if cap < 0 or issued < 0 or issued > cap:
        raise ValueError("require 0 <= issued <= cap")
    return cap - issued


def bounded_reward(cap: int, issued: int, candidate_reward: int) -> int:
    """Illustrative reward ceiling, not an approved schedule or validator."""
    if type(candidate_reward) is not int:
        raise TypeError("reward must be an exact integer")
    if candidate_reward < 0:
        raise ValueError("reward cannot be negative")
    return min(candidate_reward, mining_headroom(cap, issued))
