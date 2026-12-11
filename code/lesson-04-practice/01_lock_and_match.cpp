// 01：如何给钞票上锁 & 第④道安检门「公钥配锁」
// 要解决的问题：第 03 讲结尾，W:0 上只写了整数 owner=2，Alice 随便填张单子就把 Bob 的钱转走了！
//               在公开透明的账本上，不能写明文密码（一广播全网都看见了）。该刻一把什么样的“锁”？
// 解决方案：收钱时，把收款人 33 字节压缩公钥算成 20 字节指纹 HASH160 = RIPEMD160(SHA256(公钥)) 刻在 TxOut.lock 上；
//           花钱时，付款人在 TxIn 里交出自己的 33 字节公钥，节点重新算一次 HASH160 比对是否配得上旧锁！
// 运行方式：在本目录执行 bash run.sh 01

#include <iostream>
#include <cstring>
#include <openssl/evp.h>
#include <openssl/core_names.h>
using namespace std;

// ------------------------------------------------------------
// 对比第 03 讲的数据结构升级（只变了 TxOut 的锁！）
// 第 03 讲：struct TxOut { long long amount; unsigned int owner; };
// 第 04 讲：把谁都能伪造的整数 owner，换成 20 字节公钥哈希锁 lock[20]！
// ------------------------------------------------------------
struct OutPoint {
    unsigned char txid[32];
    unsigned int vout;
};

struct TxOut {
    long long amount;
    unsigned char lock[20]; // 20 字节公钥指纹锁：HASH160(收款人33字节压缩公钥)
};

struct UTXO {
    OutPoint id;
    TxOut coin;
};

// 从 OpenSSL 密钥对象中导出 33 字节压缩公钥（前缀 02 或 03 + 32字节 X 坐标）
bool export_pubkey_33(EVP_PKEY* key, unsigned char out_pub[33]) {
    if (EVP_PKEY_set_utf8_string_param(
            key, OSSL_PKEY_PARAM_EC_POINT_CONVERSION_FORMAT, "compressed") != 1) {
        return false;
    }
    size_t len = 0;
    if (EVP_PKEY_get_octet_string_param(
            key, OSSL_PKEY_PARAM_PUB_KEY, out_pub, 33, &len) != 1) {
        return false;
    }
    return len == 33;
}

// Bitcoin 标准公钥指纹算法 HASH160(x) = RIPEMD160( SHA256(x) )
// 输入 33 字节压缩公钥 -> 先得 32 字节 SHA-256 -> 再压成 20 字节锁芯
bool compute_hash160(const unsigned char pubkey[33], unsigned char out_lock[20]) {
    unsigned char sha_out[32];
    unsigned int sha_len = 0, ripemd_len = 0;
    if (EVP_Digest(pubkey, 33, sha_out, &sha_len, EVP_sha256(), NULL) != 1) return false;
    if (EVP_Digest(sha_out, 32, out_lock, &ripemd_len, EVP_ripemd160(), NULL) != 1) return false;
    return ripemd_len == 20;
}

// ------------------------------------------------------------
// 【第④道安检门：公钥配锁】
// 检查付款人在 TxIn 里交上来的公钥，算出的 HASH160 指纹是否等于旧钞上的 lock
// ------------------------------------------------------------
bool check_gate4_lock(const unsigned char presented_pubkey[33], const unsigned char utxo_lock[20]) {
    unsigned char actual_hash[20];
    if (!compute_hash160(presented_pubkey, actual_hash)) return false;
    return memcmp(actual_hash, utxo_lock, 20) == 0;
}

void print_hex(const unsigned char* buf, int len) {
    const char* hex = "0123456789abcdef";
    for (int i = 0; i < len; i++) cout << hex[buf[i] >> 4] << hex[buf[i] & 15];
}

int main() {
    cout << "=== 第 04 讲 · 步骤 01：给 UTXO 刻上公钥哈希锁 & 第④门配锁检查 ===\n\n";

    // 1. 生成 Bob（钞票主人）和 Alice（想偷花 W:0 的人）各自的 secp256k1 密钥对
    EVP_PKEY* bob_key   = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    EVP_PKEY* alice_key = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "secp256k1");
    if (!bob_key || !alice_key) return 1;

    unsigned char bob_pub[33], alice_pub[33];
    export_pubkey_33(bob_key, bob_pub);
    export_pubkey_33(alice_key, alice_pub);

    // 2. Bob 收钱时：计算 Bob 公钥的 20 字节 HASH160 指纹，刻进 W:0 的 lock 字段
    UTXO w0{};
    w0.id.txid[0] = 3; // W:0
    w0.id.vout = 0;
    w0.coin.amount = 8000;
    compute_hash160(bob_pub, w0.coin.lock);

    cout << "Bob 的 33字节压缩公钥 = "; print_hex(bob_pub, 33); cout << "\n";
    cout << "刻在 W:0 上的 20字节锁 = "; print_hex(w0.coin.lock, 20); cout << " (8000 聪)\n\n";

    // 3. 测试 A：Alice 拿自己的公钥去开 Bob 的 W:0
    cout << "测试 A（Alice 交出 Alice 自己的公钥想花 W:0）：\n  -> ";
    if (check_gate4_lock(alice_pub, w0.coin.lock)) {
        cout << "配锁通过\n";
    } else {
        cout << "✕ 第④门拦截！HASH160(Alice公钥) != W:0 上的锁 (lock mismatch)\n";
    }

    // 4. 测试 B：Bob 交出自己的公钥去开 W:0
    cout << "测试 B（Bob 交出 Bob 自己的公钥花 W:0）：\n  -> ";
    if (check_gate4_lock(bob_pub, w0.coin.lock)) {
        cout << "✓ 第④门通过！HASH160(Bob公钥) 与 W:0 的锁完全吻合\n\n";
    }

    // 5. 引出下一步的致命追问：公钥一旦公开，人人都能抄走！
    cout << "【引出第⑤门的追问】如果 Alice 直接把网上公开的 Bob 公钥复制粘贴进付款单，\n"
         << "第④门也能通过！节点怎样确认 Bob 本人真的动用了私钥同意这笔付款？ -> 看步骤 02！\n";

    EVP_PKEY_free(bob_key);
    EVP_PKEY_free(alice_key);
    return 0;
}
