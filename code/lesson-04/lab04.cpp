#include "ledger.hpp"
#include <cstring>
#include <iostream>
#include <type_traits>

using namespace lesson04;
using teaching::require;
static_assert(std::is_trivially_copyable<Ledger>::value, "byte snapshot needs a plain ledger");
using Snapshot = std::array<unsigned char, sizeof(Ledger)>;

static Snapshot snapshot(const Ledger& view) {
    Snapshot bytes{};
    std::memcpy(bytes.data(), &view, bytes.size());
    return bytes;
}

static void unchanged(const Ledger& view, const Snapshot& before) {
    require(std::memcmp(before.data(), &view, sizeof(view)) == 0, "ledger bytes changed");
}

static OutPoint reference(unsigned char tag) {
    OutPoint key{};
    key.txid[0] = tag;
    return key;
}

static void reject(Ledger& view, const Transaction& tx, const char* label, const char* error) {
    Snapshot before = snapshot(view);
    Result checked = validate_tx(view, tx);
    require(checked.error && std::strcmp(checked.error, error) == 0, label);
    unchanged(view, before);
    Result applied = apply_tx(view, tx);
    require(applied.error && std::strcmp(applied.error, error) == 0, label);
    unchanged(view, before);
    std::cout << label << " -> " << error << " | ledger bytes unchanged\n";
}

static void expect_coin(const Ledger& view, const OutPoint& key, Amount amount, const Lock& lock) {
    const Coin* coin = view.find(key);
    require(coin && coin->output.amount == amount && coin->output.lock == lock, "wrong coin");
}

int main() try {
    auto alice = teaching::generate_key(), bob = teaching::generate_key();
    PublicKey alice_pub = export_public(alice.get());
    Lock a = lock_for(alice_pub), b = lock_for(export_public(bob.get()));
    Ledger view = Ledger::fixture(1, a, b);
    Ledger other = Ledger::fixture(2, a, b);
    OutPoint u = reference(1), v = reference(2), w = reference(3);
    Transaction payment;
    payment.input_count = 1;
    payment.vin[0].previous = u;
    payment.output_count = 2;
    payment.vout[0] = {60000, b};
    payment.vout[1] = {39000, a};
    // 固定锁标签只用于编码向量；真实付款仍使用刚生成的密钥。
    Lock zeros{}, ones{};
    ones.fill(1);
    Ledger sample = Ledger::fixture(1, zeros, ones);
    Transaction sample_tx = payment;
    sample_tx.vout[0].lock = ones;
    sample_tx.vout[1].lock = zeros;
    require(teaching::hex(sighash(sample, sample_tx, 0)) ==
            "7b36d208cb65dcb56025ca99f659eb0dadb13c13d0d39d9a24286bdd23a47142", "SIG4 reference vector");
    sign_input(view, payment, 0, alice.get());

    Snapshot before = snapshot(view);
    Result ok = validate_tx(view, payment);
    require(!ok.error && ok.fee == 1000, "valid payment");
    unchanged(view, before);
    Bytes message = signature_preimage(view, payment, 0);
    require(message.size() == 131, "one-input two-output message length");
    std::cout << "U:0 100000 -> B:0 60000 + B:1 39000 | fee=1000\n"
              << "SIG4 preimage=" << message.size() << " bytes | validate_tx read only\n";

    Transaction changed = payment;
    sign_input(view, changed, 0, bob.get());
    reject(view, changed, "Bob presents his own key for Alice's U", "lock mismatch");
    changed.vin[0].pubkey = alice_pub;
    reject(view, changed, "Alice public key with Bob signature", "bad signature");

    changed = payment;
    changed.vout[0].amount += 1;
    reject(view, changed, "change 60000 to 60001", "bad signature");
    changed = payment;
    changed.vout[0].lock = a;
    reject(view, changed, "change recipient lock", "bad signature");
    reject(other, payment, "chain 1 signature on chain 2", "bad signature");
    changed = payment;
    sign_input(other, changed, 0, alice.get());
    reject(view, changed, "chain 2 signature on chain 1", "bad signature");
    changed = payment;
    changed.vout[1].amount = 40001;
    reject(view, changed, "output sum 100001", "overspend");
    changed = payment;
    changed.input_count = 2;
    changed.vin[1] = changed.vin[0];
    reject(view, changed, "U listed twice", "duplicate input");
    changed.vin[1].previous = reference(99);
    reject(view, changed, "unknown outpoint", "missing or spent");

    changed = payment;
    changed.vout[0].amount = -1;
    reject(view, changed, "negative output", "output range");
    changed.vout[0].amount = teaching::MAX_MONEY;
    reject(view, changed, "sum above MAX_MONEY", "output range");
    changed.vout[0].amount = std::numeric_limits<Amount>::max();
    reject(view, changed, "INT64_MAX output", "output range");
    changed = payment;
    changed.input_count = 0;
    reject(view, changed, "empty inputs", "input count");
    changed.input_count = MAX_INPUTS + 1;
    reject(view, changed, "too many inputs", "input count");
    changed = payment;
    changed.output_count = 0;
    reject(view, changed, "empty outputs", "output count");
    changed.output_count = MAX_OUTPUTS + 1;
    reject(view, changed, "too many outputs", "output count");
    changed = payment;
    changed.vin[0].signature_size = MAX_DER + 1;
    reject(view, changed, "oversize DER", "signature length");
    changed.vin[0].signature_size = 0;
    reject(view, changed, "empty DER", "signature length");
    changed = payment;
    changed.vin[0].signature[0] = 0;
    reject(view, changed, "malformed DER", "bad signature");
    changed = payment;
    changed.output_count = 3;
    changed.vout[2] = {0, a};
    sign_input(view, changed, 0, alice.get());
    reject(view, changed, "five live coins in four slots", "ledger full");

    changed = payment;
    changed.input_count = 2;
    changed.vin[1].previous = v;
    changed.vout[0].amount = 80000;
    sign_input(view, changed, 0, alice.get());
    sign_input(view, changed, 1, alice.get());
    Ledger multi = view;
    Transaction misplaced = changed;
    std::swap(misplaced.vin[0], misplaced.vin[1]);
    reject(multi, misplaced, "reordered inputs", "bad signature");
    misplaced = changed;
    misplaced.vin[1] = changed.vin[0];  // 保留第二张卡的引用，但借用第一份签名
    misplaced.vin[1].previous = v;
    reject(multi, misplaced, "signature copied to input 1", "bad signature");
    misplaced = changed;
    std::swap(misplaced.vout[0], misplaced.vout[1]);
    reject(multi, misplaced, "reordered outputs", "bad signature");
    Result both = apply_tx(multi, changed);
    require(!both.error && both.fee == 1000 && multi.size() == 3, "multi-input payment");
    require(!multi.find(u) && !multi.find(v), "both inputs spent");
    expect_coin(multi, w, 8000, b);
    expect_coin(multi, {both.txid, 0}, 80000, b);
    expect_coin(multi, {both.txid, 1}, 39000, a);
    std::cout << "U + V -> 80000 + 39000 | fee=1000 | 3 live coins\n";

    Result committed = apply_tx(view, payment);
    require(!committed.error && committed.txid == ok.txid && view.size() == 4, "commit");
    require(!view.find(u), "U spent");
    expect_coin(view, v, 20000, a);
    expect_coin(view, w, 8000, b);
    expect_coin(view, {ok.txid, 0}, 60000, b);
    expect_coin(view, {ok.txid, 1}, 39000, a);
    std::cout << "commit -> V:0=20000 W:0=8000 B:0=60000 B:1=39000 | 4 live coins\n";
    reject(view, payment, "same-chain replay after commit", "missing or spent");
    std::cout << "PASS\n";
} catch (const std::exception& error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
}
