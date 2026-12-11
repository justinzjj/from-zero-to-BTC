// 03：如何花钱转换（整张销毁旧钞 -> 生成收款与找零新钞 -> 差额变手续费）
// 核心特点：100,000 聪的 U:0 买 60,000 聪的书，不能“撕下一角”或“把原卡余额改成 40,000”，
//           而是：在本地 UTXO 表里把 U:0 整张移除，再放入两张全新编号的钞票 B:0(60,000) 和 B:1(39,000)！
// 运行方式：在本目录执行 bash run.sh 03（调用 OpenSSL 3 计算真实双 SHA-256 交易哈希 B）

#include <iostream>
#include <cstring>
#include <openssl/evp.h>
using namespace std;

const unsigned int ALICE = 1;
const unsigned int BOB   = 2;

struct OutPoint {
    unsigned char txid[32];
    unsigned int vout;
};

struct TxOut {
    long long amount;
    unsigned int owner;
};

// ------------------------------------------------------------
// 新增结构 1：TxIn（交易输入 = 销毁指针）
// 重点观察：这里故意没有 amount 字段！付款人只报旧钞编号，金额一律由节点查表获得。
// ------------------------------------------------------------
struct TxIn {
    OutPoint prev_utxo;
};

// ------------------------------------------------------------
// 新增结构 2：Transaction（一笔付款单 = 要销毁的旧钞列表 + 要印出的新钞列表）
// 重点观察：这里也没有 fee（手续费）字段，也没有“哪行是找零”的特殊标记！
// ------------------------------------------------------------
struct Transaction {
    int in_count;
    TxIn vin[4];    // 最多选 4 张旧钞合起来花
    int out_count;
    TxOut vout[4];  // 最多印 4 张新钞（货款、找零都是普通的 TxOut）
};

struct UTXO {
    OutPoint id;
    TxOut coin;
};

struct UTXOSet {
    UTXO list[16];
    int count;
};

OutPoint make_test_id(unsigned char tag, unsigned int vout) {
    OutPoint op{};
    op.txid[0] = tag;
    op.vout = vout;
    return op;
}

bool same_outpoint(const OutPoint& a, const OutPoint& b) {
    return a.vout == b.vout && memcmp(a.txid, b.txid, 32) == 0;
}

int find_utxo(const UTXOSet& set, const OutPoint& target) {
    for (int i = 0; i < set.count; i++) {
        if (same_outpoint(set.list[i].id, target)) return i;
    }
    return -1;
}

// 辅助函数：按小端序向字节数组写入整数（与第 01 讲编码规则一致）
void write_le(unsigned char* buf, int& pos, unsigned long long val, int width) {
    for (int i = 0; i < width; i++) {
        buf[pos++] = (unsigned char)((val >> (8 * i)) & 0xff);
    }
}

// 把整张付款单序列化成确定字节（本例 63 字节），做两次 SHA-256 算出新交易编号 txid（即 B）
bool compute_txid(const Transaction& tx, unsigned char out_txid[32]) {
    unsigned char raw[256];
    int pos = 0;
    write_le(raw, pos, 3, 1);                  // 教学交易格式版本 = 3（1字节）
    write_le(raw, pos, tx.in_count, 1);        // 输入个数（1字节）
    for (int i = 0; i < tx.in_count; i++) {
        memcpy(raw + pos, tx.vin[i].prev_utxo.txid, 32);
        pos += 32;
        write_le(raw, pos, tx.vin[i].prev_utxo.vout, 4);
    }
    write_le(raw, pos, tx.out_count, 1);       // 输出个数（1字节）
    for (int i = 0; i < tx.out_count; i++) {
        write_le(raw, pos, (unsigned long long)tx.vout[i].amount, 8);
        write_le(raw, pos, tx.vout[i].owner, 4);
    }

    unsigned char first_hash[32];
    unsigned int len1 = 0, len2 = 0;
    if (EVP_Digest(raw, pos, first_hash, &len1, EVP_sha256(), NULL) != 1) return false;
    if (EVP_Digest(first_hash, 32, out_txid, &len2, EVP_sha256(), NULL) != 1) return false;
    return true;
}

// 从 UTXO 表中移除一张已花掉的旧钞（把数组最后一张钞票搬过来填补空位，O(1) 完成删除）
void remove_utxo(UTXOSet& set, const OutPoint& spent_id) {
    int slot = find_utxo(set, spent_id);
    if (slot < 0) return;
    set.count--;
    set.list[slot] = set.list[set.count]; // 末尾元素搬过来填坑
}

void print_outpoint(const OutPoint& op) {
    bool rest_zero = true;
    for (int i = 1; i < 32; i++) if (op.txid[i] != 0) rest_zero = false;
    if (rest_zero && op.txid[0] == 1) { cout << "U:" << op.vout; return; }
    if (rest_zero && op.txid[0] == 2) { cout << "V:" << op.vout; return; }
    if (rest_zero && op.txid[0] == 3) { cout << "W:" << op.vout; return; }
    const char* hex = "0123456789abcdef";
    for (int i = 0; i < 4; i++) cout << hex[op.txid[i] >> 4] << hex[op.txid[i] & 15];
    cout << "..:" << op.vout;
}

void print_table(const char* title, const UTXOSet& set) {
    cout << title << "（共 " << set.count << " 张）：\n";
    long long alice_sum = 0, bob_sum = 0;
    for (int i = 0; i < set.count; i++) {
        cout << "  [" << i << "] ";
        print_outpoint(set.list[i].id);
        cout << "\t" << set.list[i].coin.amount << " 聪\t-> "
             << (set.list[i].coin.owner == ALICE ? "Alice" : "Bob") << "\n";
        if (set.list[i].coin.owner == ALICE) alice_sum += set.list[i].coin.amount;
        if (set.list[i].coin.owner == BOB)   bob_sum   += set.list[i].coin.amount;
    }
    cout << "  [钱包统计] Alice=" << alice_sum << " 聪, Bob=" << bob_sum << " 聪\n\n";
}

int main() {
    cout << "=== 第 03 步：花钱状态转换（销毁 U:0 -> 生成 B:0 与 B:1） ===\n\n";

    // 1. 准备付款前的桌面（3 张卡）
    UTXOSet chainstate{};
    chainstate.list[chainstate.count++] = { make_test_id(1, 0), {100000, ALICE} }; // U:0
    chainstate.list[chainstate.count++] = { make_test_id(2, 0), {20000,  ALICE} }; // V:0
    chainstate.list[chainstate.count++] = { make_test_id(3, 0), {8000,   BOB}   }; // W:0
    print_table("【付款前 UTXO 表】", chainstate);

    // 2. Alice 填写付款单 B：花掉 U:0，给 Bob 60,000 聪，给自己找零 39,000 聪
    Transaction txB{};
    txB.in_count = 1;
    txB.vin[0].prev_utxo = make_test_id(1, 0); // 指定销毁 U:0

    txB.out_count = 2;
    txB.vout[0] = {60000, BOB};                // 第 0 张新钞：给 Bob 的书款
    txB.vout[1] = {39000, ALICE};              // 第 1 张新钞：给 Alice 自己的找零

    // 3. 节点执行转换的三个清晰步骤：
    // (a) 查表核对输入总额与输出总额
    int slot = find_utxo(chainstate, txB.vin[0].prev_utxo);
    long long in_total  = chainstate.list[slot].coin.amount;
    long long out_total = txB.vout[0].amount + txB.vout[1].amount;
    long long fee       = in_total - out_total;
    cout << "步骤 A（查底账算差额）：输入=" << in_total << " 聪，输出=" << out_total
         << " 聪 -> 隐含手续费=" << fee << " 聪\n";

    // (b) 算出这笔交易的唯一编号 txid（即课堂上的 B）
    unsigned char txB_id[32];
    compute_txid(txB, txB_id);
    cout << "步骤 B（双SHA-256算新交易号 B）：前4字节 = ";
    const char* hex = "0123456789abcdef";
    for (int i = 0; i < 4; i++) cout << hex[txB_id[i] >> 4] << hex[txB_id[i] & 15];
    cout << "...（完整64位与 lab03 完全一致）\n";

    // (c) 撤掉已花的 U:0，插入新生成的 B:0 和 B:1
    remove_utxo(chainstate, txB.vin[0].prev_utxo);
    for (int i = 0; i < txB.out_count; i++) {
        OutPoint new_id{};
        memcpy(new_id.txid, txB_id, 32);
        new_id.vout = (unsigned int)i;
        chainstate.list[chainstate.count++] = { new_id, txB.vout[i] };
    }
    cout << "步骤 C（更新本地 UTXO 表）：已移除 U:0，并插入两张新钞（老区块 #101 原文不动）\n\n";

    // 4. 观察付款后的桌面（4 张卡：V:0、W:0 原封不动！）
    print_table("【付款后 UTXO 表】", chainstate);
    return 0;
}
