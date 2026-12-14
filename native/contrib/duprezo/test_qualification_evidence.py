import copy
import unittest
from reconcile_accounting import normalize, amount
from reconcile_chain import validate, GENESIS, ANCHOR

class EvidenceTests(unittest.TestCase):
    def test_atomic_amount(self):
        self.assertEqual(amount("0.00000001"), 1)
        for invalid in ("0.000000001", "-1", "NaN"):
            with self.assertRaises(ValueError):
                amount(invalid)

    def treasury(self):
        return {"tip": "a"*64, "height": 199, "rewards": [
            {"txid": "b"*64, "vout": 0, "blockhash": "c"*64, "height": 100,
             "amount": "25", "recipient_script": "51", "state": "mature"}]}

    def test_treasury_duplicate(self):
        d = self.treasury()
        normalize(d, "treasury")
        d["rewards"] *= 2
        with self.assertRaises(ValueError):
            normalize(d, "treasury")

    def test_treasury_maturity(self):
        d = self.treasury()
        d["height"] = 198
        with self.assertRaises(ValueError):
            normalize(d, "treasury")

    def test_treasury_amount_difference(self):
        d = self.treasury()
        changed = copy.deepcopy(d)
        changed["rewards"][0]["amount"] = "24.99999999"
        self.assertNotEqual(normalize(d, "treasury"), normalize(changed, "treasury"))

    def test_wallet_amount_difference(self):
        buckets = {"trusted": "1", "untrusted_pending": "0", "immature": "0"}
        d = {"tip": "a"*64, "height": 199,
             "balances": {"mine": dict(buckets), "watchonly": dict(buckets)},
             "outputs": [], "transactions": [], "ownership": []}
        changed = copy.deepcopy(d)
        changed["balances"]["mine"]["trusted"] = "0.99999999"
        self.assertNotEqual(normalize(d, "wallet"), normalize(changed, "wallet"))

    def test_chain_incomplete(self):
        d = {"blocks": [], "blockchain": {"chain": "main", "blocks": 88}, "utxo": {}}
        with self.assertRaises(ValueError):
            validate(d)

if __name__ == "__main__":
    unittest.main()
