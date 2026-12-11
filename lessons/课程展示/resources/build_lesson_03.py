"""生成无需联网的第 03 讲，沿用课程的导航和实际 C++ 摘录。"""
from pathlib import Path

from build_lesson_html import build, code, cols, local, note, slide, snippet

HERE = Path(__file__).resolve().parent
slides = []


def page(title, question, body, part='基础知识', source=''):
    slides.append(slide(title, question, body, source, part))


def ticket(key, amount, owner, state='', label=''):
    return (f'<div class="ticket {state}"><code>{key}</code>'
            f'<strong>{amount:,}<small> 聪</small></strong><span>{owner}</span>'
            f'{f"<em>{label}</em>" if label else ""}</div>')


def detail(title, content):
    return f'<details><summary>{title}</summary><p>{content}</p></details>'


u = ticket('U:0', 100000, 'Alice')
v = ticket('V:0', 20000, 'Alice')
w = ticket('W:0', 8000, 'Bob')
b0 = ticket('B:0', 60000, 'Bob', 'fresh', '新增 · 货款')
b1 = ticket('B:1', 39000, 'Alice', 'fresh', '新增 · 找零')

page('10 万的钞票，怎么买 6 万的东西？', '游戏规则很简单：每一张都要整张交出。',
     cols(u, '<p>把手指放在面额上。交给跑腿员后，Bob 收到 6 万，Alice 找回 3.9 万。你能算出跑腿员留下多少吗？</p>')
     + note('今天把纸钞换成以聪计价的卡片，亲手做一笔付款，再用 C++ 检查同一笔账。'),
     '第 03 讲 · UTXO 与最小账本',
     '<a href="../00-overview/btc-wallet.html">钱包 W5 · 构造付款</a> → '
     '<a href="../00-overview/btc-full-node.html">节点 N8 · 更新账本</a>')
page('三层存储与区块演进', '先指一指：花掉 U:0 后，哪里还能读到它？哪里应该查不到它？', """
<p><a href="utxo-全景图.html">打开 UTXO 存储与全网同步全景大图 ↗</a></p>
<div id="storage-lab" class="workbench">
<div class="lab-actions"><button id="pack-block">打包区块 #103（含交易 B）</button><button id="rewind-block">回到 #102</button></div>
<div class="layer-grid">
<section><h3><code>blocks/</code> 区块历史流水</h3><p>分块存储 · 只追加</p><div id="block-log"></div></section>
<section><h3><code>chainstate/</code> 本地 UTXO 表</h3><p>按键索引 · 增量删增</p><div id="state-rows"></div><small id="state-delta"></small></section>
<section><h3>钱包本地卡包</h3><p>按归属筛选 · 分别求和</p><div id="wallet-rows"></div></section></div>
<div class="lab-actions"><b>U:0 还可花吗？</b><button id="scan-blocks">逐块翻历史</button><button id="lookup-coin">按键查本地表</button></div>
<p id="lookup-result" role="status">先查一次，再打包 #103，用同样两种方法复查。</p></div>"""
     + detail('课后 · 每台全节点把什么写进硬盘？','blocks/ 的区块文件依次收录交易。全网未花输出可达上亿条、状态库可达十几 GB；几 MB 量级的单块只记本块交易。chainstate/ 用 LevelDB 持久保存当前集合，内存缓存承担近期读写。图中只展示本次付款相关的记录。'))
page('新节点和新钱包，各自要找回什么？','同样是读区块，一个要验全网的付款，一个只想找回 Alice 的钱。',
     cols('<h3>新全节点 · 建速查表</h3><p>常规首次同步从第 0 块开始。每接上一块，就删掉已花的键、插入新输出。此后验 U:0 只按键查表，省下反复翻历史的时间。</p>',
          '<h3>新手机 · 找回钱包</h3><p>助记词能恢复自己的钥匙。钱包从可能首次收款处重扫，认出自己的锁，再跟踪哪些输出已花。平时只跟进新区块。</p>')
     +note('全节点按输出编号存。Alice 的钱包只加自己的 V:0 和 B:1，得到 59,000 聪。'))
page('两台节点，听谁的？','两人从 #102 各拿一份相同的旧表。广播一块、私改一行、遇到分叉，会看到什么？', """
<div id="peers-lab" class="workbench"><div class="lab-actions">
<button data-peer="broadcast">广播 #103</button><button data-peer="tamper">节点 2 私改后付款</button><button data-peer="fork">竞争分叉与回滚</button></div>
<div class="layer-grid peers"><section><h3>节点 1 · 本地表</h3><div id="peer-one"></div></section>
<section><h3>节点 2 · 本地表</h3><div id="peer-two"></div></section></div>
<div id="fork-steps" class="lab-actions" hidden aria-label="查看回滚步骤">
<button data-step="0">① 分别接块</button><button data-step="1">② 撤下 B</button><button data-step="2">③ 接上胜链</button></div>
<div id="peer-trace" role="status"></div></div>"""
     +note('待确认时，各自的内存池可能先收到不同付款。确认时，每台节点独立验证区块，选择累计工作量最大的有效分支。'))
page('两段编号，点名一张卡', '如果只说“第 0 张”，桌上有几张符合？',
     cols(u+v, '<div class="big-equation">U <i>:</i> 0</div><p>左边是创建它的交易标识 txid，右边是它在这笔交易里的输出序号 vout，从 0 开始数。</p>')
     + note('OutPoint = txid:vout。即使卡片在桌上换了位置，编号也跟着它。'))
page('付款单要填什么？', 'Alice 选中了 U:0。她要给 Bob 哪张新卡，给自己哪张？',
     cols('<h3>交易 B 的输入</h3>'+u+'<p>只填旧卡编号。节点自己查出它值多少。</p>',
          '<h3>交易 B 的两个输出</h3>'+b0+b1)
     + note('B 是这笔交易标识的简称。两行输出按顺序获得 B:0 和 B:1。填写付款单时，旧卡还在。'))
page('剩下的 1,000 聪去了哪里？', '把付款和找零相加，再和旧卡的面额比一比。',
     '<div class="big-equation">100,000 − 60,000 − 39,000 <i>=</i> 1,000 聪</div>'
     '<p>输入的钱 = 给 Bob 的钱 + 找给 Alice 的钱 + 手续费。</p>'
     + note('手续费由差额算出。去数一数付款单，你只会找到两行输出。'))
page('把付款前后的桌面并排看', '先追踪 U:0，再找到两张从头到尾都没动的卡。',
     '<div class="transfer"><section><h3>旧桌面</h3>'
     +ticket('U:0',100000,'Alice','retire','将被销毁')+v+w+
     '</section><section class="txbox"><h3>→ 交易 B →</h3><p>输入　U:0</p><hr>'
     '<p>输出　B:0 · 60,000<br>　　　B:1 · 39,000</p><hr><p>差额手续费　1,000 聪</p></section>'
     '<section><h3>新桌面</h3>'+v+w+b0+b1+'</section></div>'
     +note('“销毁”指从可花集合中移除。历史交易 U 仍能在区块中找到。'))
page('一笔付款过四道门', '假如最后一步才发现钱不够，桌上的第一张卡该留在哪里？',
     '<ol class="gates"><li>查存在<p>每个编号都能在桌上找到。</p></li><li>查重复<p>一笔里，每张卡只数一次。</p></li>'
     '<li>算金额<p>金额合法，输入 ≥ 输出。</p></li><li>一起换卡<p>全部通过才撤旧卡、放新卡。</p></li></ol>'
     +note('原子更新：要么整笔完成，要么保持原样。'))
page('两张小钞也能合着付', 'Bob 要收 110,000 聪，Alice 的哪一张卡都不够。',
     cols(u+v,'<h3>试着凑一凑</h3><p>选两张不同的卡，就有 120,000 聪可用。给 Bob 110,000，找回 9,000，手续费是多少？</p>')
     +note('下一页勾选 U:0 和 V:0，输入你的方案。两张旧卡都会整张用掉。'))
sandbox = """
<div id="sandbox">
<div class="totals" aria-label="当前余额"><span>Alice <b id="alice"></b> 聪</span><span>Bob <b id="bob"></b> 聪</span></div>
<fieldset id="controls"><legend>交易桌面</legend><div class="desk"><div id="cards"></div><div>
<p id="inputs"></p><div class="fields"><label>Bob 收款（聪）<input id="pay" inputmode="numeric" value="60000"></label>
<label>Alice 找零（聪）<input id="change" inputmode="numeric" value="39000"></label></div>
<p id="fee" aria-live="polite"></p><button id="submit">提交交易</button> <button id="reset">重置桌面</button>
</div></div><details open><summary>课堂反例 · 每次从初始桌面演示</summary><div class="examples">
<button data-case="over">超额花钱</button><button data-case="dup">同一张钞票填两次</button>
<button data-case="replay">重放同一笔交易（双花）</button><button data-case="steal">偷花 Bob 的 W:0</button>
</div></details></fieldset>
<ol class="checks"><li>查卡片存在</li><li>查重复输入</li><li>算输入 ≥ 输出</li><li>原子更新</li></ol>
<p id="verdict" role="status"></p></div>
"""
page('交易沙盒', '勾选卡片，改金额，再提交。成功后可点新卡 B:0 继续付款。', sandbox, '动手推演')
page('同一笔付款，两种起点', '为什么投影上有三张旧卡，程序只打印一张？',
     cols('<h3>桌面演示 · 3 → 4</h3>'+u+v+w, '<h3>C++ 最小测试 · 1 → 2</h3>'+u+
          '<p>ledger.hpp 的 class Ledger 就是中栏 chainstate 速查表的内存极简版。它只存可花卡片。为了逐行核对，夹具只放 U:0。桌面多放 V:0、W:0，让我们看清未选卡片保持原样。</p>'), '实验尝试')
page('在 C++ 里填同一张付款单', '找出指向旧卡的一行，再找出创建两个输出的两行。',
     snippet(3,'lab03.cpp','static Transaction payment','static void print_book')+note('收款标识 2 对应 Bob，1 对应 Alice。payment 只组装数据，账本此时还没变。'),
     '实验尝试',local(3,'lab03.cpp'))
page('运行最小账本', '先预测 BEFORE 和 AFTER 各有几行，再从仓库根目录运行。',
     code('bash code/lesson-03/run.sh')+cols('<h3>check · 预检</h3><p>只读旧卡，算出 1,000 聪差额。</p>',
     '<h3>apply · 提交</h3><p>重查当前桌面，输出 ACCEPT fee=1000。AFTER 中两个键的摘要相同，末尾分别是 :0 和 :1。</p>')
     +note('失败实验还会逐行核对旧账本。全部断言通过时，最后一行是 ALL CHECKS PASSED。'),
     '实验尝试',local(3,'ledger.cpp')+' · '+local(3,'run.sh'))
page('谁同意花掉 Bob 的钱？', '让 Alice 花 W:0，把钱找给自己。为什么金额全对，Bob 还是吃了亏？',
     cols(w,'<h3>ACCEPT · 谁签的字？</h3><p>最小账本只查卡和金额。知道编号的人也能交付款单。第 04 讲把数字签名与旧卡的花费条件对上，验证谁有权花。</p>')
     +detail('课后 · 真实字段与字节','Core 的 Coin 保存输出、创建高度与 coinbase 标记。P2WPKH 的一条网络输出占 31 字节；chainstate 另用压缩格式。')
     +detail('课后 · 选币与账户模型','多选输入会影响交易大小，也可能关联钱包活动。Ethereum 按账户记录余额，同一发送者用 nonce 排定交易顺序。')
     +detail('课后 · 查找代价','教学数组从头逐行查找，最坏比较 n 次。详见讲义第三部分的比较次数、空间开销与实测方法。'),
     '实验尝试','<a href="讲义.md">讲义 · 三、课后进阶与拓展阅读</a>')

if __name__ == '__main__':
    build(3, slides, adjacent=2, next_lesson=4, lesson_title='UTXO 与最小账本',
          nav_extra='<a href="utxo-全景图.html">UTXO 全景图 ↗</a>',
          extra_css=(HERE / 'lesson_03.css').read_text(),
          extra_js=(HERE / 'lesson_03.js').read_text())
