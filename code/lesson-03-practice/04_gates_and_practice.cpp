// 04：节点的四道安检门、防双花、多张小钞合并付款 & 课堂动手练习
// 核心特点：为什么任何一处出错时，原账本必须纹丝不动？
//           先用只读函数 check_tx 闯过四道门，全绿之后 apply_tx 才真正删旧钞、添新钞（原子更新）。
// 运行方式：在本目录执行 bash run.sh 04

#include <iostream>
#include <cstring>
#include <openssl/evp.h>
using namespace std;

const unsigned int ALICE   = 1;
const unsigned int BOB     = 2;
const unsigned int CHARLIE = 3;
const long long MAX_MONEY  = 21000000LL * 100000000LL; // 2100 万 BTC 上限（单位：聪）
const int MAX_UTXOS        = 16;

struct OutPoint { unsigned char txid[32]; unsigned int vout; };
struct TxOut    { long long amount; unsigned int owner; };
struct TxIn     { OutPoint prev_utxo; };
struct Transaction {
    int in_count;
    TxIn vin[4];
    int out_count;
    TxOut vout[4];
};
struct UTXO    { OutPoint id; TxOut coin; };
struct UTXOSet { UTXO list[MAX_UTXOS]; int count; };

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

// 安全加法：先用减法检查剩余额度再相加，防止超大整数导致 int64 溢出绕回负数
bool safe_add(long long& total, long long value) {
    if (value < 0 || value > MAX_MONEY - total) return false;
    total += value;
    return true;
}

void write_le(unsigned char* buf, int& pos, unsigned long long val, int width) {
    for (int i = 0; i < width; i++) buf[pos++] = (unsigned char)((val >> (8 * i)) & 0xff);
}

void compute_txid(const Transaction& tx, unsigned char out_txid[32]) {
    unsigned char raw[256];
    int pos = 0;
    write_le(raw, pos, 3, 1);
    write_le(raw, pos, tx.in_count, 1);
    for (int i = 0; i < tx.in_count; i++) {
        memcpy(raw + pos, tx.vin[i].prev_utxo.txid, 32);
        pos += 32;
        write_le(raw, pos, tx.vin[i].prev_utxo.vout, 4);
    }
    write_le(raw, pos, tx.out_count, 1);
    for (int i = 0; i < tx.out_count; i++) {
        write_le(raw, pos, (unsigned long long)tx.vout[i].amount, 8);
        write_le(raw, pos, tx.vout[i].owner, 4);
    }
    unsigned char h1[32];
    unsigned int l1 = 0, l2 = 0;
    EVP_Digest(raw, pos, h1, &l1, EVP_sha256(), NULL);
    EVP_Digest(h1, 32, out_txid, &l2, EVP_sha256(), NULL);
}

// ------------------------------------------------------------
// 核心安检函数（只读！绝对不修改 set）：依次闯过节点的四道门
// 返回 nullptr 表示全部通过；否则返回具体的拒绝原因字符串。
// ------------------------------------------------------------
const char* check_tx(const UTXOSet& set, const Transaction& tx, long long& fee_out) {
    if (tx.in_count < 1 || tx.in_count > 4)   return "输入数量非法";
    if (tx.out_count < 1 || tx.out_count > 4) return "输出数量非法";

    long long in_total = 0, out_total = 0;

    for (int i = 0; i < tx.in_count; i++) {
        // 【安检门 1：同单不能把同一张卡填两次】
        for (int j = 0; j < i; j++) {
            if (same_outpoint(tx.vin[j].prev_utxo, tx.vin[i].prev_utxo)) {
                return "拒绝：同一笔交易重复引用同一张钞票 (duplicate input)";
            }
        }
        // 【安检门 2：钞票必须仍在当前 UTXO 表中】
        int slot = find_utxo(set, tx.vin[i].prev_utxo);
        if (slot < 0) {
            return "拒绝：钞票不存在或已花掉 (missing or spent)";
        }
        if (!safe_add(in_total, set.list[slot].coin.amount)) return "拒绝：输入金额越界";
    }

    // 【安检门 3：输出金额非负且 输入总额 >= 输出总额】
    for (int i = 0; i < tx.out_count; i++) {
        if (!safe_add(out_total, tx.vout[i].amount)) {
            return "拒绝：输出金额为负或超出上限 (output range)";
        }
    }
    if (out_total > in_total) {
        return "拒绝：花出的钱超过输入旧钞总额 (overspend)";
    }
    if (set.count - tx.in_count + tx.out_count > MAX_UTXOS) {
        return "拒绝：超出教学账本容量";
    }

    fee_out = in_total - out_total;
    return nullptr; // 全绿通过！
}

// ------------------------------------------------------------
// 【安检门 4：原子更新】必须先完整通过 check_tx，才一次性删旧钞、加新钞
// ------------------------------------------------------------
bool apply_tx(UTXOSet& set, const Transaction& tx, unsigned char new_txid[32], const char* label) {
    long long fee = 0;
    const char* err = check_tx(set, tx, fee);
    if (err != nullptr) {
        cout << "✕ [" << label << "] " << err << " -> 账本保持原样（共 " << set.count << " 张）\n";
        return false;
    }

    compute_txid(tx, new_txid);
    // 1. 删除所有被消费的旧钞
    for (int i = 0; i < tx.in_count; i++) {
        int slot = find_utxo(set, tx.vin[i].prev_utxo); // 每次重查下标，因为填坑会移动元素
        set.count--;
        set.list[slot] = set.list[set.count];
    }
    // 2. 插入所有新生成的钞票
    for (int i = 0; i < tx.out_count; i++) {
        OutPoint id{};
        memcpy(id.txid, new_txid, 32);
        id.vout = (unsigned int)i;
        set.list[set.count++] = { id, tx.vout[i] };
    }
    cout << "✓ [" << label << "] 成功！手续费=" << fee << " 聪 -> 当前账本共 " << set.count << " 张\n";
    return true;
}

void print_summary(const UTXOSet& set) {
    long long a = 0, b = 0, c = 0;
    for (int i = 0; i < set.count; i++) {
        if (set.list[i].coin.owner == ALICE)   a += set.list[i].coin.amount;
        if (set.list[i].coin.owner == BOB)     b += set.list[i].coin.amount;
        if (set.list[i].coin.owner == CHARLIE) c += set.list[i].coin.amount;
    }
    cout << "  当前余额汇总 -> Alice: " << a << " 聪 | Bob: " << b
         << " 聪 | Charlie: " << c << " 聪\n\n";
}

int main() {
    cout << "=== 第 04 步：四道安检门、防双花与多张碎钞合并 ===\n\n";

    UTXOSet chainstate{};
    chainstate.list[chainstate.count++] = { make_test_id(1, 0), {100000, ALICE} }; // U:0
    chainstate.list[chainstate.count++] = { make_test_id(2, 0), {20000,  ALICE} }; // V:0
    chainstate.list[chainstate.count++] = { make_test_id(3, 0), {8000,   BOB}   }; // W:0
    print_summary(chainstate);

    // 1. 正常付款 B：Alice 花 U:0(100,000) -> Bob 60,000 + Alice 找零 39,000
    Transaction txB{};
    txB.in_count = 1;
    txB.vin[0].prev_utxo = make_test_id(1, 0);
    txB.out_count = 2;
    txB.vout[0] = {60000, BOB};
    txB.vout[1] = {39000, ALICE};

    unsigned char txB_id[32]{};
    apply_tx(chainstate, txB, txB_id, "正常买书付款 B");
    print_summary(chainstate);

    // 2. 常见作弊拦截测试
    unsigned char dummy[32]{};
    apply_tx(chainstate, txB, dummy, "重放刚才的交易 B（双花 U:0）");

    Transaction dup{};
    dup.in_count = 2;
    dup.vin[0].prev_utxo = make_test_id(2, 0); // V:0
    dup.vin[1].prev_utxo = make_test_id(2, 0); // 同一单再填一次 V:0！
    dup.out_count = 1;
    dup.vout[0] = {40000, BOB};
    apply_tx(chainstate, dup, dummy, "同一单填两次 V:0 想把 2 万变 4 万");

    Transaction over{};
    over.in_count = 1;
    over.vin[0].prev_utxo = make_test_id(2, 0); // V:0 只有 20,000
    over.out_count = 1;
    over.vout[0] = {25000, BOB};                // 却想花 25,000
    apply_tx(chainstate, over, dummy, "超额花钱 25,000 > 20,000");
    cout << "\n";

    // 3. 多张碎钞合并付款：Alice 把 V:0(20,000) 和找零 B:1(39,000) 合起来付给 Bob 58,000 聪
    OutPoint B_change{};
    memcpy(B_change.txid, txB_id, 32);
    B_change.vout = 1; // B:1 是刚才找给 Alice 的 39,000 聪

    Transaction merge_tx{};
    merge_tx.in_count = 2;
    merge_tx.vin[0].prev_utxo = make_test_id(2, 0); // V:0 (20,000)
    merge_tx.vin[1].prev_utxo = B_change;           // B:1 (39,000)
    merge_tx.out_count = 1;
    merge_tx.vout[0] = {58000, BOB};                // 合出 59,000，付 58,000，留 1,000 手续费
    apply_tx(chainstate, merge_tx, dummy, "合并两张小钞 V:0 + B:1 付款");
    print_summary(chainstate);

    // =========================================================================
    // 【课堂动手练习】现在 Bob 手里有一张 B:0（编号 txid=txB_id, vout=0，面额 60,000 聪）。
    // 请帮 Bob 构造一笔新交易 pay_charlie：
    //   - 输入花掉 B:0
    //   - 输出 0 给 CHARLIE 转 50,000 聪，输出 1 给 BOB 自己找零 9,500 聪（手续费 500 聪）
    //   - 调用 apply_tx 和 print_summary 看看结果！
    // =========================================================================


    // 4. 留给下一讲（第 04 讲）的悬念：如果 Alice 直接填 Bob 的 W:0 转给自己呢？
    Transaction steal{};
    steal.in_count = 1;
    steal.vin[0].prev_utxo = make_test_id(3, 0); // W:0 明明锁给 Bob！
    steal.out_count = 1;
    steal.vout[0] = {8000, ALICE};               // Alice 却填单子转给自己！
    cout << "【思考悬念】四道门只查了编号和金额，没查 Bob 的数字签名：\n";
    apply_tx(chainstate, steal, dummy, "未经授权偷花 Bob 的 W:0");
    print_summary(chainstate);

    return 0;
}
