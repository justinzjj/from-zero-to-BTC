// 01：如何存 UTXO 与计算余额
// 核心特点：全节点不存“Alice 余额 = 120000”这样的账户总表，
//           只存一张张“还没花掉的钞票（UTXO）”；某人的余额由钱包筛选累加得出。
// 运行方式：在本目录执行 bash run.sh 01
// 语法说明：本文件可独立编译，只使用基础 struct、定长数组和 for 循环，无额外头文件封装。

#include <iostream>
#include <cstring>
using namespace std;

// 简化身份编号（第 04 讲会升级为真实的 20 字节公钥哈希锁）
const unsigned int ALICE   = 1;
const unsigned int BOB     = 2;
const unsigned int CHARLIE = 3;

// ------------------------------------------------------------
// 数据结构 1：OutPoint（钞票的唯一身份证 = 哪笔交易印的 : 第几张）
// ------------------------------------------------------------
struct OutPoint {
    unsigned char txid[32]; // 创建这张钞票的交易哈希（32字节）
    unsigned int vout;      // 这笔交易输出列表里的序号（从 0 开始数）
};

// ------------------------------------------------------------
// 数据结构 2：TxOut（钞票上印着的面额与归属条件）
// ------------------------------------------------------------
struct TxOut {
    long long amount;       // 面额，单位是整数“聪”（1 BTC = 100,000,000 聪）
    unsigned int owner;     // 锁给谁（真实 Bitcoin 这里是锁定脚本 scriptPubKey）
};

// ------------------------------------------------------------
// 数据结构 3：UTXO（全节点本地 chainstate 表里存的一行记录）
// ------------------------------------------------------------
struct UTXO {
    OutPoint id;            // 查找键（Key）：txid : vout
    TxOut coin;             // 记录值（Value）：面额与锁
};

// ------------------------------------------------------------
// 数据结构 4：UTXOSet（全节点内存/本地数据库维护的“当前未花费钞票池”）
// ------------------------------------------------------------
const int MAX_UTXOS = 16;
struct UTXOSet {
    UTXO list[MAX_UTXOS];   // 存放当前所有还没花掉的钞票
    int count;              // 当前表里共有几张有效钞票
};

// 辅助函数：把身份编号转成名字，方便屏幕阅读
const char* owner_name(unsigned int owner) {
    if (owner == ALICE)   return "Alice(1)";
    if (owner == BOB)     return "Bob(2)";
    if (owner == CHARLIE) return "Charlie(3)";
    return "Other";
}

// 辅助函数：把 32 字节 txid 的前 4 字节打印成可读标签（教学夹具首字节 1/2/3 标为 U/V/W）
void print_outpoint(const OutPoint& op) {
    bool rest_zero = true;
    for (int i = 1; i < 32; i++) {
        if (op.txid[i] != 0) rest_zero = false;
    }
    if (rest_zero && op.txid[0] == 1) { cout << "U:" << op.vout; return; }
    if (rest_zero && op.txid[0] == 2) { cout << "V:" << op.vout; return; }
    if (rest_zero && op.txid[0] == 3) { cout << "W:" << op.vout; return; }

    const char* hex = "0123456789abcdef";
    for (int i = 0; i < 4; i++) {
        cout << hex[op.txid[i] >> 4] << hex[op.txid[i] & 15];
    }
    cout << "..:" << op.vout;
}

// 辅助函数：构造一张教学测试用的旧钞编号（首字节填 tag，其余 31 字节补 0）
OutPoint make_test_id(unsigned char tag, unsigned int vout) {
    OutPoint op;
    memset(op.txid, 0, 32);
    op.txid[0] = tag;
    op.vout = vout;
    return op;
}

// 打印当前全节点 UTXO 表里的全部未花费钞票
void print_utxo_set(const UTXOSet& set) {
    cout << "当前节点 UTXO 表（共 " << set.count << " 张未花费钞票）：\n";
    for (int i = 0; i < set.count; i++) {
        cout << "  槽位[" << i << "]  编号=";
        print_outpoint(set.list[i].id);
        cout << "\t面额=" << set.list[i].coin.amount << " 聪"
             << "\t锁给=" << owner_name(set.list[i].coin.owner) << "\n";
    }
}

// 钱包如何算某人的余额？——扫描属于这个人的所有未花费钞票并相加
long long wallet_balance(const UTXOSet& set, unsigned int who) {
    long long sum = 0;
    for (int i = 0; i < set.count; i++) {
        if (set.list[i].coin.owner == who) {
            sum += set.list[i].coin.amount;
        }
    }
    return sum;
}

int main() {
    cout << "=== 第 01 步：如何存 UTXO 与计算个人余额 ===\n\n";

    // 初始化一个空的全节点 UTXO 表
    UTXOSet chainstate;
    chainstate.count = 0;

    // 放入与课堂桌面完全一致的三张初始未花钞票：
    // U:0（历史区块 #101 产生）：100,000 聪，属于 Alice
    chainstate.list[chainstate.count++] = { make_test_id(1, 0), {100000, ALICE} };
    // V:0（历史区块 #102 产生）：20,000 聪，属于 Alice
    chainstate.list[chainstate.count++] = { make_test_id(2, 0), {20000,  ALICE} };
    // W:0（历史区块 #102 产生）：8,000 聪，属于 Bob
    chainstate.list[chainstate.count++] = { make_test_id(3, 0), {8000,   BOB}   };

    print_utxo_set(chainstate);

    cout << "\n钱包各自筛选求和：\n";
    cout << "  Alice 钱包可用余额 = " << wallet_balance(chainstate, ALICE) << " 聪（由 U:0 + V:0 凑成）\n";
    cout << "  Bob   钱包可用余额 = " << wallet_balance(chainstate, BOB)   << " 聪（由 W:0 凑成）\n";

    // 【课堂小试】试着在上面再往 chainstate 插入一张属于 BOB 的 5000 聪钞票，观察表行数和 Bob 余额的变化。
    return 0;
}
