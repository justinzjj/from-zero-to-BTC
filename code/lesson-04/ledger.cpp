#include "ledger.hpp"

namespace lesson04 {
static bool same_key(const OutPoint& a, const OutPoint& b) {
    return a.txid == b.txid && a.index == b.index;
}

Ledger Ledger::fixture(std::uint32_t chain, const Lock& alice, const Lock& bob) {
    Ledger view;
    view.chain_id = chain;
    view.count = 3;
    for (int i = 0; i < view.count; ++i) view.coins[i].key.txid[0] = i + 1;
    view.coins[0].output = {100000, alice};
    view.coins[1].output = {20000, alice};
    view.coins[2].output = {8000, bob};
    return view;
}

const Coin* Ledger::find(const OutPoint& key) const {
    for (int i = 0; i < count; ++i) {
        if (same_key(coins[i].key, key)) return &coins[i];
    }
    return nullptr;
}

PublicKey export_public(EVP_PKEY* key) {
    Bytes bytes = teaching::compressed_public(key);
    PublicKey result{};
    teaching::require(bytes.size() == result.size(), "compressed public length");
    std::copy(bytes.begin(), bytes.end(), result.begin());
    return result;
}

Lock lock_for(const PublicKey& pubkey) {
    Bytes bytes = teaching::hash160(Bytes(pubkey.begin(), pubkey.end()));
    Lock lock{};
    teaching::require(bytes.size() == lock.size(), "HASH160 length");
    std::copy(bytes.begin(), bytes.end(), lock.begin());
    return lock;
}

// 导入的是交易里携带的公钥字节；验证端没有付款人的私钥。
static teaching::Key import_public(PublicKey bytes) {
    teaching::Key key(nullptr, EVP_PKEY_free);
    if (bytes[0] != 2 && bytes[0] != 3) return key;
    using ImportContext = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
    ImportContext ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr), EVP_PKEY_CTX_free);
    teaching::require(ctx && EVP_PKEY_fromdata_init(ctx.get()) == 1, "EC import init");
    char group[] = "secp256k1";
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, group, 0),
        OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, bytes.data(), bytes.size()),
        OSSL_PARAM_construct_end()
    };
    EVP_PKEY* raw = nullptr;
    int status = EVP_PKEY_fromdata(ctx.get(), &raw, EVP_PKEY_PUBLIC_KEY, params);
    key.reset(raw);
    if (status != 1) key.reset();
    return key;
}

static const char* shape_error(const Transaction& tx) {
    if (tx.input_count < 1 || tx.input_count > MAX_INPUTS) return "input count";
    if (tx.output_count < 1 || tx.output_count > MAX_OUTPUTS) return "output count";
    return nullptr;
}

static void put_reference(Bytes& bytes, const OutPoint& key) {
    bytes.insert(bytes.end(), key.txid.begin(), key.txid.end());
    teaching::put_le(bytes, key.index, 4);
}

static void put_output(Bytes& bytes, const TxOut& out) {
    teaching::put_le(bytes, out.amount, 8);
    bytes.insert(bytes.end(), out.lock.begin(), out.lock.end());
}

static void put_outputs(Bytes& bytes, const Transaction& tx) {
    teaching::put_le(bytes, tx.output_count, 1);
    for (int i = 0; i < tx.output_count; ++i) put_output(bytes, tx.vout[i]);
}

Bytes signature_preimage(const Ledger& view, const Transaction& tx, int input_index) {
    teaching::require(shape_error(tx) == nullptr, "transaction shape");
    teaching::require(input_index >= 0 && input_index < tx.input_count, "input index");
    Bytes bytes{'S','I','G','4'};
    teaching::put_le(bytes, view.chain(), 4);
    teaching::put_le(bytes, input_index, 1);
    teaching::put_le(bytes, tx.input_count, 1);
    for (int i = 0; i < tx.input_count; ++i) {
        const Coin* old = view.find(tx.vin[i].previous);
        teaching::require(old != nullptr, "missing or spent");
        put_reference(bytes, old->key);
        put_output(bytes, old->output);
    }
    put_outputs(bytes, tx);
    return bytes;
}

Hash256 sighash(const Ledger& view, const Transaction& tx, int input_index) {
    return teaching::sha256(signature_preimage(view, tx, input_index));
}

void sign_input(const Ledger& view, Transaction& tx, int input_index, EVP_PKEY* key) {
    Bytes message = signature_preimage(view, tx, input_index);
    Bytes sig = teaching::sign_message(key, message);  // EVP 内部只哈希一次
    teaching::require(!sig.empty() && sig.size() <= MAX_DER, "signature size");
    TxIn& in = tx.vin[input_index];
    in.pubkey = export_public(key);
    in.signature_size = static_cast<int>(sig.size());
    std::copy(sig.begin(), sig.end(), in.signature);
}

static Hash256 transaction_id(const Transaction& tx) {
    Bytes bytes{'T','X','N','4'};
    teaching::put_le(bytes, tx.input_count, 1);
    for (int i = 0; i < tx.input_count; ++i) {
        const TxIn& in = tx.vin[i];
        put_reference(bytes, in.previous);
        bytes.insert(bytes.end(), in.pubkey.begin(), in.pubkey.end());
        teaching::put_le(bytes, in.signature_size, 1);
        bytes.insert(bytes.end(), in.signature, in.signature + in.signature_size);
    }
    put_outputs(bytes, tx);
    return teaching::double_sha256(bytes);
}

static bool add_amount(Amount& total, Amount value) {
    if (value < 0 || value > teaching::MAX_MONEY - total) return false;
    total += value;
    return true;
}

Result validate_tx(const Ledger& view, const Transaction& tx) {
    const char* shape = shape_error(tx);
    if (shape) return {shape, 0, {}};
    const Coin* old[MAX_INPUTS]{};
    // 1. 旧卡在当前账本中吗？
    for (int i = 0; i < tx.input_count; ++i) {
        old[i] = view.find(tx.vin[i].previous);
        if (!old[i]) return {"missing or spent", 0, {}};
    }
    // 2. 同一张卡有没有交两次？
    for (int i = 0; i < tx.input_count; ++i) {
        for (int j = 0; j < i; ++j) {
            if (old[i] == old[j]) return {"duplicate input", 0, {}};
        }
    }
    // 3. 先查范围再求和；费用只能来自输入与输出之差。
    Amount incoming = 0, outgoing = 0;
    for (int i = 0; i < tx.input_count; ++i) {
        if (!add_amount(incoming, old[i]->output.amount)) return {"input range", 0, {}};
    }
    for (int i = 0; i < tx.output_count; ++i) {
        if (!add_amount(outgoing, tx.vout[i].amount)) return {"output range", 0, {}};
    }
    if (outgoing > incoming) return {"overspend", 0, {}};
    // 4. 每一把公钥都要对应自己引用的旧锁。
    for (int i = 0; i < tx.input_count; ++i) {
        if (lock_for(tx.vin[i].pubkey) != old[i]->output.lock) return {"lock mismatch", 0, {}};
    }
    // 5. 验证端从本地视图重建每个输入的签名消息。
    for (int i = 0; i < tx.input_count; ++i) {
        const TxIn& in = tx.vin[i];
        if (in.signature_size < 1 || in.signature_size > MAX_DER) return {"signature length", 0, {}};
        auto key = import_public(in.pubkey);
        Bytes sig(in.signature, in.signature + in.signature_size);
        if (!key || !teaching::verify_message(key.get(), signature_preimage(view, tx, i), sig))
            return {"bad signature", 0, {}};
    }
    // 四个槽是教学容器限制；还须保证新卡编号不覆盖已有记录。
    if (view.size() - tx.input_count + tx.output_count > CAPACITY) return {"ledger full", 0, {}};
    Hash256 id = transaction_id(tx);
    for (int i = 0; i < tx.output_count; ++i) {
        if (view.find({id, static_cast<std::uint32_t>(i)})) return {"output key exists", 0, {}};
    }
    return {nullptr, incoming - outgoing, id};
}

Result apply_tx(Ledger& view, const Transaction& tx) {
    Result result = validate_tx(view, tx);
    if (result.error) return result;
    Ledger staged = view;
    for (int i = 0; i < tx.input_count; ++i) {
        // 删除时末项前移，下一张卡需要重新查找。
        const Coin* old = staged.find(tx.vin[i].previous);
        int slot = static_cast<int>(old - staged.coins);
        --staged.count;
        staged.coins[slot] = staged.coins[staged.count];
        staged.coins[staged.count] = {};
    }
    for (int i = 0; i < tx.output_count; ++i) {
        OutPoint key{result.txid, static_cast<std::uint32_t>(i)};
        staged.coins[staged.count++] = {key, tx.vout[i]};
    }
    view = staged;  // 单线程课堂账本的一次提交
    return result;
}
}
