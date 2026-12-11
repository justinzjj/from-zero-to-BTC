// 04：多张钞票合并签名、跨链防重放 & 课堂动手练习
// 要解决的引申问题：
//   1. 当 Alice 同时花两张自己的钞票（U:0 + V:0）凑钱时，只签一个章够不够？能不能把第 0 行的章复制到第 1 行？
//      答：不行！每行输入必须各自签一份带自己行号（input_index = 0, 1）的确认单（况且两张钞票可能属于不同地址/私钥）。
//   2. 如果另一条山寨分叉链（chain_id = 2）也有一模一样的旧钞 U:0，坏人把链 1 的签名单搬过去重放怎么办？
//      答：确认单里签入了 chain_id，链 2 节点用 chain_id=2 重拼确认单，第⑤门直接拒收！
// 运行方式：在本目录执行 bash run.sh 04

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
struct Transaction { int in_count; TxIn vin[4]; int out_count; TxOut vout[4]; };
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

const char* validate_tx(const UTXOSet& view, const Transaction& tx, long long& fee_out) {
    if (tx.in_count < 1 || tx.in_count > 4)   return "输入数量非法";
    if (tx.out_count < 1 || tx.out_count > 4) return "输出数量非法";
    long long in_total = 0, out_total = 0;
    int slots[4]{};
    for (int i = 0; i < tx.in_count; i++) {
        slots[i] = find_utxo(view, tx.vin[i].prev_utxo);
        if (slots[i] < 0) return "第①门拒绝：missing or spent";
        for (int j = 0; j < i; j++)
            if (same_outpoint(tx.vin[j].prev_utxo, tx.vin[i].prev_utxo)) return "第②门拒绝：duplicate input";
        if (!safe_add(in_total, view.list[slots[i]].coin.amount)) return "第③门拒绝：输入溢出";
    }
    for (int i = 0; i < tx.out_count; i++)
        if (!safe_add(out_total, tx.vout[i].amount)) return "第③门拒绝：output range";
    if (out_total > in_total) return "第③门拒绝：overspend";
    if (view.count - tx.in_count + tx.out_count > MAX_UTXOS) return "账本已满";

    for (int i = 0; i < tx.in_count; i++) {
        unsigned char pub_hash[20];
        compute_hash160(tx.vin[i].pubkey, pub_hash);
        if (memcmp(pub_hash, view.list[slots[i]].coin.lock, 20) != 0) return "第④门拒绝：lock mismatch";
        if (tx.vin[i].sig_len <= 0 || tx.vin[i].sig_len > 72) return "第⑤门拒绝：signature length";
        unsigned char sheet[1024];
        int len = build_confirm_sheet(view, tx, i, sheet);
        EVP_PKEY* pub = import_pubkey_33(tx.vin[i].pubkey);
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        bool ok = pub && ctx &&
                  EVP_DigestVerifyInit(ctx, NULL, EVP_sha256(), NULL, pub) == 1 &&
                  EVP_DigestVerify(ctx, tx.vin[i].signature, tx.vin[i].sig_len, sheet, len) == 1;
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(pub);
        if (!ok) return "第⑤门拒绝：bad signature";
    }
    fee_out = in_total - out_total;
    return nullptr;
}

bool apply_tx(UTXOSet& ledger, const Transaction& tx, unsigned char out_txid[32], const char* label) {
    long long fee = 0;
    const char* err = validate_tx(ledger, tx, fee);
    if (err != nullptr) {
        cout << "✕ [" << label << "] " << err << "\n";
        return false;
    }
    UTXOSet next = ledger;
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
    ledger = next;
    cout << "✓ [" << label << "] 成功！手续费=" << fee << " 聪 -> 账本现有 " << ledger.count << " 张\n";
    return true;
}

long long balance_of(const UTXOSet& set, const unsigned char lock[20]) {
    long long s = 0;
    for (int i = 0; i < set.count; i++) if (memcmp(set.list[i].coin.lock, lock, 20) == 0) s += set.list[i].coin.amount;
    return s;
}

int main() {
    cout << "=== 第 04 讲 · 步骤 04：多输入分别签名、跨链保护与课堂练习 ===\n\n";

    EVP_PKEY* alice_key   = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    EVP_PKEY* bob_key     = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    EVP_PKEY* charlie_key = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    unsigned char pub[33], alice_lock[20], bob_lock[20], charlie_lock[20];
    export_pubkey_33(alice_key, pub);   compute_hash160(pub, alice_lock);
    export_pubkey_33(bob_key, pub);     compute_hash160(pub, bob_lock);
    export_pubkey_33(charlie_key, pub); compute_hash160(pub, charlie_lock);

    UTXOSet chain1{};
    chain1.chain_id = 1;
    chain1.list[chain1.count++] = { make_test_id(1, 0), {} };
    chain1.list[0].coin.amount = 100000; memcpy(chain1.list[0].coin.lock, alice_lock, 20);
    chain1.list[chain1.count++] = { make_test_id(2, 0), {} };
    chain1.list[1].coin.amount = 20000;  memcpy(chain1.list[1].coin.lock, alice_lock, 20);
    chain1.list[chain1.count++] = { make_test_id(3, 0), {} };
    chain1.list[2].coin.amount = 8000;   memcpy(chain1.list[2].coin.lock, bob_lock, 20);

    // 复制一条拥有相同初始旧钞的分叉链 2
    UTXOSet chain2 = chain1;
    chain2.chain_id = 2;

    // 1. 多输入合并付款：Alice 同时花 U:0(100,000) + V:0(20,000) = 120,000，付给 Bob 80,000，找零 39,000
    Transaction multi{};
    multi.in_count = 2;
    multi.vin[0].prev_utxo = make_test_id(1, 0); // U:0
    multi.vin[1].prev_utxo = make_test_id(2, 0); // V:0
    multi.out_count = 2;
    multi.vout[0].amount = 80000; memcpy(multi.vout[0].lock, bob_lock, 20);
    multi.vout[1].amount = 39000; memcpy(multi.vout[1].lock, alice_lock, 20);

    // 如果只签第 0 行，然后直接把第 0 行的签名复制到第 1 行，能蒙混过关吗？
    sign_input(chain1, multi, 0, alice_key);
    multi.vin[1].sig_len = multi.vin[0].sig_len;
    memcpy(multi.vin[1].pubkey, multi.vin[0].pubkey, 33);
    memcpy(multi.vin[1].signature, multi.vin[0].signature, 72);

    unsigned char txM_id[32]{};
    apply_tx(chain1, multi, txM_id, "偷懒把输入0的签名直接复制给输入1");

    // 正确做法：为输入 1 单独签它自己的确认单（input_index = 1）
    sign_input(chain1, multi, 1, alice_key);
    // 顺手测试把链 1 签好的单子拿到链 2 重放
    apply_tx(chain2, multi, txM_id, "把链1签好的交易搬到链2重放");
    // 在链 1 正式提交
    apply_tx(chain1, multi, txM_id, "链1两输入分别签字合并付款");

    cout << "  当前链1余额 -> Alice=" << balance_of(chain1, alice_lock)
         << " 聪, Bob=" << balance_of(chain1, bob_lock)
         << " 聪, Charlie=" << balance_of(chain1, charlie_lock) << " 聪\n\n";

    // =========================================================================
    // 【课堂动手练习】现在 Bob 刚刚收到了一张 80,000 聪的新钞（txid = txM_id, vout = 0）！
    // 请帮 Bob 构造一笔交易 bob_pay，转给 Charlie 50,000 聪（lock 填 charlie_lock），
    // 给 Bob 自己找零 29,000 聪（lock 填 bob_lock，留 1,000 聪手续费）：
    //   提示：别忘了调用 sign_input(chain1, bob_pay, 0, bob_key) 用 Bob 的私钥盖章！
    //         试试如果误传了 alice_key，会在第几道门被拦住？
    // =========================================================================
    (void)charlie_lock;

    EVP_PKEY_free(alice_key);
    EVP_PKEY_free(bob_key);
    EVP_PKEY_free(charlie_key);
    return 0;
}
