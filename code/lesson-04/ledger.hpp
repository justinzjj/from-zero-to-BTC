#pragma once
#include "../lesson-02/crypto.hpp"

namespace lesson04 {
using teaching::Amount;
using teaching::Bytes;
using teaching::Hash256;
using Lock = std::array<unsigned char, 20>;
using PublicKey = std::array<unsigned char, 33>;
constexpr int MAX_INPUTS = 4, MAX_OUTPUTS = 4, CAPACITY = 4;
constexpr int MAX_DER = 72;  // 两个 secp256k1 标量的 DER 签名上限

struct OutPoint { Hash256 txid{}; std::uint32_t index = 0; };
struct TxIn {
    OutPoint previous{};
    PublicKey pubkey{};
    int signature_size = 0;
    unsigned char signature[MAX_DER]{};
};
struct TxOut { Amount amount = 0; Lock lock{}; };
struct Transaction {
    int input_count = 0, output_count = 0;
    TxIn vin[MAX_INPUTS]{};
    TxOut vout[MAX_OUTPUTS]{};
};
struct Coin { OutPoint key; TxOut output; };
struct Result { const char* error; Amount fee; Hash256 txid; };

class Ledger {
    Coin coins[CAPACITY]{};
    int count = 0;
    std::uint32_t chain_id = 0;
    friend Result apply_tx(Ledger&, const Transaction&);
public:
    static Ledger fixture(std::uint32_t chain, const Lock& alice, const Lock& bob);
    int size() const { return count; }
    std::uint32_t chain() const { return chain_id; }
    const Coin* find(const OutPoint& key) const;
};

Lock lock_for(const PublicKey& pubkey);
PublicKey export_public(EVP_PKEY* key);
Bytes signature_preimage(const Ledger& view, const Transaction& tx, int input_index);
Hash256 sighash(const Ledger& view, const Transaction& tx, int input_index);
void sign_input(const Ledger& view, Transaction& tx, int input_index, EVP_PKEY* key);
Result validate_tx(const Ledger& view, const Transaction& tx);
Result apply_tx(Ledger& view, const Transaction& tx);
}
