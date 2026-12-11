// 02：签字确认单（预映像 Preimage）与第⑤道安检门「公钥验章」
// 要解决的两个核心问题：
//   问题 1（防抄公钥 & 防半路改收款人）：光交公钥不够，必须用私钥盖章；而且盖章不能只签“我花 U:0”，
//          必须把“花哪张旧钞”和“新钞转给谁、转多少聪”绑在一起签，否则快递员半路能把收款人改成自己！
//   问题 2（鸡生蛋死循环）：签名本身要装进 TxIn.signature 里。如果规定“对装好签名的整笔交易盖章”，
//          那在你还没算出签名之前，整笔交易还没拼好，怎么盖章？！
// 解决方案（两张纸分离）：
//   ① 盖章前：抽取不含签名的核心承诺字段，拼成「签字确认单（预映像 Preimage，本例 131 字节）」，用私钥签名；
//   ② 盖章后：把公钥和签名塞进 TxIn，最后再对完整交易做双 SHA-256 算出新钞编号 txid！
// 运行方式：在本目录执行 bash run.sh 02

#include <iostream>
#include <cstring>
#include <openssl/evp.h>
#include <openssl/core_names.h>
#include <openssl/param_build.h>
using namespace std;

struct OutPoint { unsigned char txid[32]; unsigned int vout; };
struct TxOut    { long long amount; unsigned char lock[20]; };

// ------------------------------------------------------------
// 对比第 03 讲升级后的 TxIn：除了旧钞编号，新增了 33 字节公钥 + DER 签名！
// ------------------------------------------------------------
struct TxIn {
    OutPoint prev_utxo;           // 要花哪张旧钞（如 U:0）
    unsigned char pubkey[33];     // 开锁证据 1：33 字节压缩公钥（过第④门）
    unsigned char signature[72];  // 开锁证据 2：私钥对“签字确认单”盖的章（过第⑤门）
    int sig_len;                  // DER 签名实际字节长度（通常 70~72 字节）
};

struct Transaction {
    int in_count;
    TxIn vin[4];
    int out_count;
    TxOut vout[4];
};

bool export_pubkey_33(EVP_PKEY* key, unsigned char out_pub[33]) {
    if (EVP_PKEY_set_utf8_string_param(key, OSSL_PKEY_PARAM_EC_POINT_CONVERSION_FORMAT, "compressed") != 1) return false;
    size_t len = 0;
    return EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_PUB_KEY, out_pub, 33, &len) == 1 && len == 33;
}

// 验证端只拿到交易里附带的 33 字节公钥（绝对拿不到付款人私钥！），将其还原为仅含公钥的 EVP_PKEY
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
    EVP_PKEY* pub_only = NULL;
    if (EVP_PKEY_fromdata(ctx, &pub_only, EVP_PKEY_PUBLIC_KEY, params) != 1) pub_only = NULL;
    EVP_PKEY_CTX_free(ctx);
    return pub_only;
}

bool compute_hash160(const unsigned char pub33[33], unsigned char out_lock[20]) {
    unsigned char h[32];
    unsigned int l1 = 0, l2 = 0;
    return EVP_Digest(pub33, 33, h, &l1, EVP_sha256(), NULL) == 1 &&
           EVP_Digest(h, 32, out_lock, &l2, EVP_ripemd160(), NULL) == 1;
}

void write_le(unsigned char* buf, int& pos, unsigned long long val, int width) {
    for (int i = 0; i < width; i++) buf[pos++] = (unsigned char)((val >> (8 * i)) & 0xff);
}

// ------------------------------------------------------------
// 核心函数 1：构造第 input_index 个输入的「签字确认单（预映像 Preimage）」
// 注意看它签了什么、没签什么：
//   ✓ 签了：链编号(chain_id) + 当前输入行号 + 旧钞编号/旧金额/旧锁 + 所有新输出的金额与收款锁
//   ✕ 没签：TxIn 里的 signature 本身！（从而完美解开“鸡生蛋”死循环）
// 对一笔 1 进 2 出的交易，拼出来恰好是 4 + 4 + 1 + 1 + 64 + 1 + 56 = 131 字节！
// ------------------------------------------------------------
int build_confirm_sheet(unsigned int chain_id, const Transaction& tx, int input_index,
                        long long old_amount, const unsigned char old_lock[20],
                        unsigned char out_buf[512]) {
    int pos = 0;
    memcpy(out_buf + pos, "SIG4", 4); pos += 4;           // 1. 协议标签（4字节）
    write_le(out_buf, pos, chain_id, 4);                  // 2. 哪条链？（4字节，防跨链重放）
    write_le(out_buf, pos, (unsigned int)input_index, 1); // 3. 签第几行输入？（1字节）
    write_le(out_buf, pos, (unsigned int)tx.in_count, 1); // 4. 输入总数（1字节）

    // 5. 列出旧钞编号、旧金额、旧锁（本例单输入，共 32 + 4 + 8 + 20 = 64 字节）
    memcpy(out_buf + pos, tx.vin[0].prev_utxo.txid, 32); pos += 32;
    write_le(out_buf, pos, tx.vin[0].prev_utxo.vout, 4);
    write_le(out_buf, pos, (unsigned long long)old_amount, 8);
    memcpy(out_buf + pos, old_lock, 20); pos += 20;

    // 6. 列出所有新输出的金额和收款锁（2 个输出 × 28 字节 + 1 字节计数 = 57 字节）
    write_le(out_buf, pos, (unsigned int)tx.out_count, 1);
    for (int i = 0; i < tx.out_count; i++) {
        write_le(out_buf, pos, (unsigned long long)tx.vout[i].amount, 8);
        memcpy(out_buf + pos, tx.vout[i].lock, 20); pos += 20;
    }
    return pos;
}

// 钱包侧：用私钥对「签字确认单」做 SHA-256 + ECDSA 签名，并把公钥与签名装进 TxIn
bool wallet_sign_input(unsigned int chain_id, Transaction& tx, int input_index,
                       long long old_amount, const unsigned char old_lock[20], EVP_PKEY* priv_key) {
    unsigned char sheet[512];
    int sheet_len = build_confirm_sheet(chain_id, tx, input_index, old_amount, old_lock, sheet);

    export_pubkey_33(priv_key, tx.vin[input_index].pubkey);

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    size_t sig_len = sizeof(tx.vin[input_index].signature);
    bool ok = ctx &&
              EVP_DigestSignInit(ctx, NULL, EVP_sha256(), NULL, priv_key) == 1 &&
              EVP_DigestSign(ctx, tx.vin[input_index].signature, &sig_len, sheet, sheet_len) == 1;
    EVP_MD_CTX_free(ctx);
    tx.vin[input_index].sig_len = ok ? (int)sig_len : 0;
    return ok;
}

// ------------------------------------------------------------
// 【第⑤道安检门：节点重建同一张确认单，仅凭公钥核验签名】
// ------------------------------------------------------------
bool check_gate5_signature(unsigned int chain_id, const Transaction& tx, int input_index,
                           long long old_amount, const unsigned char old_lock[20]) {
    unsigned char sheet[512];
    int sheet_len = build_confirm_sheet(chain_id, tx, input_index, old_amount, old_lock, sheet);

    EVP_PKEY* pub_only = import_pubkey_33(tx.vin[input_index].pubkey);
    if (!pub_only) return false;

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    bool ok = ctx &&
              EVP_DigestVerifyInit(ctx, NULL, EVP_sha256(), NULL, pub_only) == 1 &&
              EVP_DigestVerify(ctx, tx.vin[input_index].signature, tx.vin[input_index].sig_len,
                               sheet, sheet_len) == 1;
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(pub_only);
    return ok;
}

int main() {
    cout << "=== 第 04 讲 · 步骤 02：签字确认单（131字节）与第⑤门验章 ===\n\n";

    EVP_PKEY* alice_key = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    EVP_PKEY* bob_key   = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    unsigned char alice_pub[33], bob_pub[33], alice_lock[20], bob_lock[20];
    export_pubkey_33(alice_key, alice_pub); compute_hash160(alice_pub, alice_lock);
    export_pubkey_33(bob_key, bob_pub);     compute_hash160(bob_pub, bob_lock);

    // 构造 Alice 花 U:0(100,000) -> Bob 60,000 + Alice 找零 39,000
    Transaction tx{};
    tx.in_count = 1;
    tx.vin[0].prev_utxo.txid[0] = 1; // U:0
    tx.out_count = 2;
    tx.vout[0].amount = 60000; memcpy(tx.vout[0].lock, bob_lock, 20);
    tx.vout[1].amount = 39000; memcpy(tx.vout[1].lock, alice_lock, 20);

    // 1. Alice 用自己的真私钥给确认单盖章
    wallet_sign_input(1, tx, 0, 100000, alice_lock, alice_key);
    cout << "1. Alice 正常签字完成（DER 签名长度 = " << tx.vin[0].sig_len << " 字节）\n";
    cout << "   节点验章结果 -> "
         << (check_gate5_signature(1, tx, 0, 100000, alice_lock) ? "✓ 第⑤门通过！\n\n" : "✕ 失败\n\n");

    // 2. 攻击 A：Bob 抄来 Alice 的公开公钥混过第④门，但用 Bob 自己的私钥盖章
    Transaction forged = tx;
    wallet_sign_input(1, forged, 0, 100000, alice_lock, bob_key);
    memcpy(forged.vin[0].pubkey, alice_pub, 33); // 强行换回 Alice 的公钥企图蒙混过关
    cout << "2. 攻击 A（抄 Alice 公钥 + 盖 Bob 私钥的章）：\n   节点验章结果 -> "
         << (check_gate5_signature(1, forged, 0, 100000, alice_lock)
             ? "通过\n" : "✕ 第⑤门拦截！公钥与签名不匹配 (bad signature)\n\n");

    // 3. 攻击 B：Alice 签完字后，半路有人把给 Bob 的 60,000 偷偷少改了 1 聪（59,999，仍不超支！）
    Transaction tampered = tx;
    tampered.vout[0].amount = 59999;
    cout << "3. 攻击 B（签完字后把收款金额从 60,000 改成 59,999，保留 Alice 原签名）：\n   节点验章结果 -> "
         << (check_gate5_signature(1, tampered, 0, 100000, alice_lock)
             ? "通过\n" : "✕ 第⑤门拦截！节点重拼的确认单字节已变，原签名立即失效！\n");

    EVP_PKEY_free(alice_key);
    EVP_PKEY_free(bob_key);
    return 0;
}
