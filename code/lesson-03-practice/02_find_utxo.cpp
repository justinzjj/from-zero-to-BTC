// 02：如何在 UTXO 表中按编号查找旧钞票
// 核心特点：付款人在输入里只填“我要花哪张卡（txid : vout）”，不填金额！
//           全节点必须拿这个编号去自己的本地 UTXO 表里查找：
//           1. 找到了 -> 确认这张卡还没花过，并从自己的表里读出真实面额；
//           2. 找不到 -> 说明要么从未存在过，要么以前花掉时已经从表里删了，直接拒收（不用翻老区块）。
// 运行方式：在本目录执行 bash run.sh 02

#include <iostream>
#include <cstring>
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

struct UTXO {
    OutPoint id;
    TxOut coin;
};

const int MAX_UTXOS = 16;
struct UTXOSet {
    UTXO list[MAX_UTXOS];
    int count;
};

OutPoint make_test_id(unsigned char tag, unsigned int vout) {
    OutPoint op;
    memset(op.txid, 0, 32);
    op.txid[0] = tag;
    op.vout = vout;
    return op;
}

void print_outpoint(const OutPoint& op) {
    if (op.txid[0] == 1) cout << "U:" << op.vout;
    else if (op.txid[0] == 2) cout << "V:" << op.vout;
    else if (op.txid[0] == 3) cout << "W:" << op.vout;
    else cout << "未知票:" << op.vout;
}

// ------------------------------------------------------------
// 核心函数 1：判断两个钞票编号是否完全相同
// 思考：为什么不能只比较 a.vout == b.vout ？
// 答：因为 U:0、V:0、W:0 的序号 vout 全是 0！必须 32 字节 txid 和 vout 同时相等。
// ------------------------------------------------------------
bool same_outpoint(const OutPoint& a, const OutPoint& b) {
    if (a.vout != b.vout) {
        return false;
    }
    // memcmp 逐字节比较两段 32 字节数组，完全相同时返回 0
    return memcmp(a.txid, b.txid, 32) == 0;
}

// ------------------------------------------------------------
// 核心函数 2：在本地 UTXO 表中查找一张钞票
// 返回值：找到时返回它在 list 数组里的槽位下标（0 ~ count-1）；找不到返回 -1。
// （注：教学用数组循环 O(n) 方便逐行观察；真实 Bitcoin Core 的 chainstate 用哈希/键值表近似 O(1) 查找）
// ------------------------------------------------------------
int find_utxo(const UTXOSet& set, const OutPoint& target) {
    for (int i = 0; i < set.count; i++) {
        if (same_outpoint(set.list[i].id, target)) {
            return i;
        }
    }
    return -1;
}

void demo_query(const UTXOSet& set, const OutPoint& query, const char* scene) {
    cout << "【查询场景：" << scene << "】 请求查找编号 ";
    print_outpoint(query);
    int slot = find_utxo(set, query);
    if (slot >= 0) {
        cout << " -> 命中槽位[" << slot << "]！节点读出真实面额 = "
             << set.list[slot].coin.amount << " 聪（可花）\n";
    } else {
        cout << " -> 返回 -1（当前 UTXO 表无此票：不存在或已花掉，直接拒绝！）\n";
    }
}

int main() {
    cout << "=== 第 02 步：如何按 OutPoint (txid:vout) 查找旧钞票 ===\n\n";

    UTXOSet chainstate{};
    chainstate.list[chainstate.count++] = { make_test_id(1, 0), {100000, ALICE} }; // U:0
    chainstate.list[chainstate.count++] = { make_test_id(2, 0), {20000,  ALICE} }; // V:0
    chainstate.list[chainstate.count++] = { make_test_id(3, 0), {8000,   BOB}   }; // W:0

    // 1. 正常查存在的 U:0
    demo_query(chainstate, make_test_id(1, 0), "查 Alice 的 U:0");

    // 2. 正常查存在的 W:0（验证不会和同样 vout=0 的 U:0 混淆）
    demo_query(chainstate, make_test_id(3, 0), "查 Bob 的 W:0");

    // 3. 交易号对（U），但输出序号写错了（U:1）
    demo_query(chainstate, make_test_id(1, 1), "交易号对但序号错 U:1");

    // 4. 伪造一张根本不存在（或早已花掉被移出表）的钞票
    demo_query(chainstate, make_test_id(9, 0), "伪造或已花掉的票");

    return 0;
}
