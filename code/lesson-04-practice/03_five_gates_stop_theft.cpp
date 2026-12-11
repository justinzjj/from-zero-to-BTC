// 03：拼齐五道安检门（共用检查核心 validate_tx）—— 彻底堵死第 03 讲“偷花 W:0”漏洞！
// 核心结构：
//   前 3 道门（第 03 讲已学）：① 旧钞存在  ② 同单输入无重复  ③ 金额合法且不超支
//   后 2 道门（第 04 讲新增）：④ 公钥配得上旧钞的锁  ⑤ 签名对得上本次确认单
// 什么叫“共用检查核心”？
//   validate_tx 只读不改账本！无论交易刚进内存池(mempool)、矿工组块预演，还是正式接块(apply_tx)，
//   全节点都在调这同一个 validate_tx 函数，绝不把五道门规则重复写三遍！
// 运行方式：在本目录执行 bash run.sh 03

#include <iostream>
#include <cstring>
#include <openssl/evp.h>
#include <openssl/core_names.h>
#include <openssl/param_build.h>
using namespace std;

const long long MAX_MONEY = 21000000LL * 100000000LL;
const int MAX_UTXOS       = 16;

struct OutPoint { unsigned char txid[32]; unsigned int vout; };
struct TxOut    { long long amount; unsigned char lock[20]; };
struct TxIn {
    OutPoint prev_utxo;
    unsigned char pubkey[33];
    unsigned char signature[72];
    int sig_len;
};
struct Transaction {
    int in_count;
    TxIn vin[4];
    int out_count;
    TxOut vout[4];
};
struct UTXO    { OutPoint id; TxOut coin; };
struct UTXOSet { unsigned int chain_id; UTXO list[MAX_UTXOS]; int count; };

OutPoint make_test_id(unsigned char tag, unsigned int vout) {
    OutPoint op{}; op.txid[0] = tag; op.vout = vout; return op;
}
bool same_outpoint(const OutPoint& a, const OutPoint& b) {
    return a.vout == b.vout && memcmp(a.txid, b.txid, 32) == 0;
}
int find_utxo(const UTXOSet& set, const OutPoint& target) {
    for (int i = 0; i < set.count; i++) if (same_outpoint(set.list[i].id, target)) return i;
    return -1;
}
bool safe_add(long long& total, long long val) {
    if (val < 0 || val > MAX_MONEY - total) return false;
    total += val; return true;
}
void write_le(unsigned char* buf, int& pos, unsigned long long val, int width) {
    for (int i = 0; i < width; i++) buf[pos++] = (unsigned char)((val >> (8 * i)) & 0xff);
}
bool export_pubkey_33(EVP_PKEY* key, unsigned char out_pub[33]) {
    if (EVP_PKEY_set_utf8_string_param(key, OSSL_PKEY_PARAM_EC_POINT_CONVERSION_FORMAT, "compressed") != 1) return false;
    size_t len = 0;
    return EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_PUB_KEY, out_pub, 33, &len) == 1 && len == 33;
}
EVP_PKEY* import_pubkey_33(const unsigned char pub33[33]) {
    if (pub33[0] != 0x02 && pub33[0] != 0x03) return NULL;
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_from_name(NULL, "EC", NULL);
    if (!ctx || EVP_PKEY_fromdata_init(ctx) != 1) { EVP_PKEY_CTX_free(ctx); return NULL; }
    char group[] = "secp256k1";
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, group, 0),
        OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, (void*)pub33, 33),
        OSSL_PARAM_construct_end()
    };
    EVP_PKEY* pub = NULL;
    if (EVP_PKEY_fromdata(ctx, &pub, EVP_PKEY_PUBLIC_KEY, params) != 1) pub = NULL;
    EVP_PKEY_CTX_free(ctx);
    return pub;
}
bool compute_hash160(const unsigned char pub33[33], unsigned char out_lock[20]) {
    unsigned char h[32]; unsigned int l1 = 0, l2 = 0;
    return EVP_Digest(pub33, 33, h, &l1, EVP_sha256(), NULL) == 1 &&
           EVP_Digest(h, 32, out_lock, &l2, EVP_ripemd160(), NULL) == 1;
}

// 构造第 input_index 行的签字确认单（支持多输入：按顺序列出全部输入引用的旧钞资料 + 全部新输出）
int build_confirm_sheet(const UTXOSet& view, const Transaction& tx, int input_index, unsigned char out[1024]) {
    int pos = 0;
    memcpy(out + pos, "SIG4", 4); pos += 4;
    write_le(out, pos, view.chain_id, 4);
    write_le(out, pos, (unsigned int)input_index, 1);
    write_le(out, pos, (unsigned int)tx.in_count, 1);
    for (int i = 0; i < tx.in_count; i++) {
        int slot = find_utxo(view, tx.vin[i].prev_utxo);
        memcpy(out + pos, tx.vin[i].prev_utxo.txid, 32); pos += 32;
        write_le(out, pos, tx.vin[i].prev_utxo.vout, 4);
        write_le(out, pos, (unsigned long long)view.list[slot].coin.amount, 8);
        memcpy(out + pos, view.list[slot].coin.lock, 20); pos += 20;
    }
    write_le(out, pos, (unsigned int)tx.out_count, 1);
    for (int i = 0; i < tx.out_count; i++) {
        write_le(out, pos, (unsigned long long)tx.vout[i].amount, 8);
        memcpy(out + pos, tx.vout[i].lock, 20); pos += 20;
    }
    return pos;
}

// 签完字后，对包含公钥和签名的完整交易做双 SHA-256，算出新钞的 txid
void compute_txid(const Transaction& tx, unsigned char out_txid[32]) {
    unsigned char raw[1024]; int pos = 0;
    memcpy(raw + pos, "TXN4", 4); pos += 4;
    write_le(raw, pos, (unsigned int)tx.in_count, 1);
    for (int i = 0; i < tx.in_count; i++) {
        memcpy(raw + pos, tx.vin[i].prev_utxo.txid, 32); pos += 32;
        write_le(raw, pos, tx.vin[i].prev_utxo.vout, 4);
        memcpy(raw + pos, tx.vin[i].pubkey, 33); pos += 33;
        write_le(raw, pos, (unsigned int)tx.vin[i].sig_len, 1);
        memcpy(raw + pos, tx.vin[i].signature, tx.vin[i].sig_len); pos += tx.vin[i].sig_len;
    }
    write_le(raw, pos, (unsigned int)tx.out_count, 1);
    for (int i = 0; i < tx.out_count; i++) {
        write_le(raw, pos, (unsigned long long)tx.vout[i].amount, 8);
        memcpy(raw + pos, tx.vout[i].lock, 20); pos += 20;
    }
    unsigned char h1[32]; unsigned int l1 = 0, l2 = 0;
    EVP_Digest(raw, pos, h1, &l1, EVP_sha256(), NULL);
    EVP_Digest(h1, 32, out_txid, &l2, EVP_sha256(), NULL);
}

void sign_input(const UTXOSet& view, Transaction& tx, int input_index, EVP_PKEY* key) {
    unsigned char sheet[1024];
    int len = build_confirm_sheet(view, tx, input_index, sheet);
    export_pubkey_33(key, tx.vin[input_index].pubkey);
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    size_t sig_len = sizeof(tx.vin[input_index].signature);
    EVP_DigestSignInit(ctx, NULL, EVP_sha256(), NULL, key);
    EVP_DigestSign(ctx, tx.vin[input_index].signature, &sig_len, sheet, len);
    tx.vin[input_index].sig_len = (int)sig_len;
    EVP_MD_CTX_free(ctx);
}

// ============================================================
// 共用检查核心 validate_tx（只读！过五道安检门，不动账本一根毫毛）
// ============================================================
const char* validate_tx(const UTXOSet& view, const Transaction& tx, long long& fee_out) {
    if (tx.in_count < 1 || tx.in_count > 4)   return "输入数量非法";
    if (tx.out_count < 1 || tx.out_count > 4) return "输出数量非法";

    long long in_total = 0, out_total = 0;
    int slots[4]{};

    // 先过第 ①、② 门并累计输入总额
    for (int i = 0; i < tx.in_count; i++) {
        slots[i] = find_utxo(view, tx.vin[i].prev_utxo);
        if (slots[i] < 0) return "第①门拒绝：旧钞不存在或已花掉 (missing or spent)";
        for (int j = 0; j < i; j++) {
            if (same_outpoint(tx.vin[j].prev_utxo, tx.vin[i].prev_utxo))
                return "第②门拒绝：同单重复引用同一张钞票 (duplicate input)";
        }
        if (!safe_add(in_total, view.list[slots[i]].coin.amount)) return "第③门拒绝：输入金额溢出";
    }

    // 第 ③ 门：金额范围与守恒
    for (int i = 0; i < tx.out_count; i++) {
        if (!safe_add(out_total, tx.vout[i].amount)) return "第③门拒绝：输出金额越界 (output range)";
    }
    if (out_total > in_total) return "第③门拒绝：输出超过输入总额 (overspend)";
    if (view.count - tx.in_count + tx.out_count > MAX_UTXOS) return "账本容量已满";

    // 第 ④、⑤ 门：逐个输入核对“公钥配锁”与“确认单签名”
    for (int i = 0; i < tx.in_count; i++) {
        unsigned char pub_hash[20];
        compute_hash160(tx.vin[i].pubkey, pub_hash);
        if (memcmp(pub_hash, view.list[slots[i]].coin.lock, 20) != 0) {
            return "第④门拒绝：交来的公钥配不上旧钞的锁 (lock mismatch)";
        }
        if (tx.vin[i].sig_len <= 0 || tx.vin[i].sig_len > 72) return "第⑤门拒绝：签名长度非法";

        unsigned char sheet[1024];
        int len = build_confirm_sheet(view, tx, i, sheet);
        EVP_PKEY* pub = import_pubkey_33(tx.vin[i].pubkey);
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        bool ok = pub && ctx &&
                  EVP_DigestVerifyInit(ctx, NULL, EVP_sha256(), NULL, pub) == 1 &&
                  EVP_DigestVerify(ctx, tx.vin[i].signature, tx.vin[i].sig_len, sheet, len) == 1;
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(pub);
        if (!ok) return "第⑤门拒绝：数字签名无效或交易内容被篡改 (bad signature)";
    }

    fee_out = in_total - out_total;
    return nullptr; // 五道门全绿！
}

// 原子提交：在临时副本上撤旧添新，全部完成后一次性替换真实账本
bool apply_tx(UTXOSet& ledger, const Transaction& tx, unsigned char out_txid[32], const char* label) {
    long long fee = 0;
    const char* err = validate_tx(ledger, tx, fee);
    if (err != nullptr) {
        cout << "✕ [" << label << "] " << err << " -> 账本纹丝不动\n";
        return false;
    }
    UTXOSet next = ledger; // 在临时副本上改
    compute_txid(tx, out_txid);
    for (int i = 0; i < tx.in_count; i++) {
        int slot = find_utxo(next, tx.vin[i].prev_utxo);
        next.count--;
        next.list[slot] = next.list[next.count];
    }
    for (int i = 0; i < tx.out_count; i++) {
        OutPoint id{}; memcpy(id.txid, out_txid, 32); id.vout = (unsigned int)i;
        next.list[next.count++] = { id, tx.vout[i] };
    }
    ledger = next; // 一次性原子提交！
    cout << "✓ [" << label << "] 五门全绿提交！手续费=" << fee << " 聪 -> 账本现有 " << ledger.count << " 张\n";
    return true;
}

long long balance_of(const UTXOSet& set, const unsigned char lock[20]) {
    long long s = 0;
    for (int i = 0; i < set.count; i++) if (memcmp(set.list[i].coin.lock, lock, 20) == 0) s += set.list[i].coin.amount;
    return s;
}

int main() {
    cout << "=== 第 04 讲 · 步骤 03：五道安检门正式堵死“偷花 W:0”漏洞 ===\n\n";

    EVP_PKEY* alice_key = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    EVP_PKEY* bob_key   = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    unsigned char alice_pub[33], bob_pub[33], alice_lock[20], bob_lock[20];
    export_pubkey_33(alice_key, alice_pub); compute_hash160(alice_pub, alice_lock);
    export_pubkey_33(bob_key, bob_pub);     compute_hash160(bob_pub, bob_lock);

    // 初始桌面：U:0(100,000 Alice)、V:0(20,000 Alice)、W:0(8,000 Bob)
    UTXOSet chainstate{};
    chainstate.chain_id = 1;
    chainstate.list[chainstate.count++] = { make_test_id(1, 0), {} };
    chainstate.list[0].coin.amount = 100000; memcpy(chainstate.list[0].coin.lock, alice_lock, 20);
    chainstate.list[chainstate.count++] = { make_test_id(2, 0), {} };
    chainstate.list[1].coin.amount = 20000;  memcpy(chainstate.list[1].coin.lock, alice_lock, 20);
    chainstate.list[chainstate.count++] = { make_test_id(3, 0), {} };
    chainstate.list[2].coin.amount = 8000;   memcpy(chainstate.list[2].coin.lock, bob_lock, 20);

    // 1. 重演第 03 讲结尾：Alice 企图偷花 Bob 的 W:0(8,000) 转给自己！
    Transaction steal{};
    steal.in_count = 1;
    steal.vin[0].prev_utxo = make_test_id(3, 0); // 指向 Bob 的 W:0
    steal.out_count = 1;
    steal.vout[0].amount = 8000; memcpy(steal.vout[0].lock, alice_lock, 20);

    unsigned char dummy[32]{};
    // 尝试 1：Alice 用自己的钥匙签字硬闯
    sign_input(chainstate, steal, 0, alice_key);
    apply_tx(chainstate, steal, dummy, "Alice 用自己钥匙偷花 Bob 的 W:0");

    // 尝试 2：Alice 把 Bob 公开的公钥贴上去混过第④门，但仍用 Alice 签名
    memcpy(steal.vin[0].pubkey, bob_pub, 33);
    apply_tx(chainstate, steal, dummy, "Alice 贴上 Bob 公钥偷花 W:0");
    cout << "  -> Bob 的余额依然稳稳是 " << balance_of(chainstate, bob_lock) << " 聪！\n\n";

    // 2. Alice 正当花自己的 U:0(100,000) 买书：给 Bob 60,000，找零 39,000
    Transaction buy{};
    buy.in_count = 1;
    buy.vin[0].prev_utxo = make_test_id(1, 0);
    buy.out_count = 2;
    buy.vout[0].amount = 60000; memcpy(buy.vout[0].lock, bob_lock, 20);
    buy.vout[1].amount = 39000; memcpy(buy.vout[1].lock, alice_lock, 20);
    sign_input(chainstate, buy, 0, alice_key);

    // 先演示只读入池预检（调用共用检查核心 validate_tx）
    long long preview_fee = 0;
    validate_tx(chainstate, buy, preview_fee);
    cout << "只读预检(validate_tx)通过，预估手续费=" << preview_fee
         << " 聪；此时未接块，账本仍是 " << chainstate.count << " 张\n";

    // 再正式接块提交（内部调用同一个 validate_tx）
    unsigned char txB_id[32]{};
    apply_tx(chainstate, buy, txB_id, "Alice 正式签字买书付款 B");
    cout << "  -> 最新余额：Alice=" << balance_of(chainstate, alice_lock)
         << " 聪, Bob=" << balance_of(chainstate, bob_lock) << " 聪\n";

    EVP_PKEY_free(alice_key);
    EVP_PKEY_free(bob_key);
    return 0;
}
