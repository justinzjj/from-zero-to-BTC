"""生成第 04 讲的独立课堂展示。C++ 摘录直接取自课程代码。"""
from pathlib import Path
import re

from build_lesson_html import build, code, local, note, ref, slide, table

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
TITLE = '授权验证与共用检查核心'
slides = []


def page(title, question, body, source='', part='基础知识'):
    slides.append(slide(title, question, body, source, part))


def tile(title, text):
    return f'<div class="l4-tile"><h3>{title}</h3><p>{text}</p></div>'


def ticket(key, amount, owner):
    short_lock = {'Alice': 'a17c…', 'Bob': 'b082…'}[owner]
    return (f'<div class="l4-ticket"><code>{key}</code><strong>{amount:,} <small>聪</small></strong>'
            f'<p>🔒 {owner} · <code>{short_lock}</code></p></div>')


def grid(*cards):
    layout = 'l4-row' if len(cards) == 3 else 'l4-grid'
    return f'<div class="{layout}">' + ''.join(cards) + '</div>'


def path(*names):
    return '<div class="l4-sequence">' + '<i aria-hidden="true">→</i>'.join(
        f'<b>{name}</b>' for name in names) + '</div>'


def detail(label, body):
    return f'<details class="l4-detail"><summary>{label}</summary><p>{body}</p></details>'


u = ticket('U:0', 100000, 'Alice')
v = ticket('V:0', 20000, 'Alice')
w = ticket('W:0', 8000, 'Bob')
wallet = '<a href="../00-overview/btc-wallet.html">钱包 W5 交易构造 · W6 签名与见证装配</a>'
node = '<a href="../00-overview/btc-full-node.html">节点 N3 单笔交易入池检查 · N5 共用交易与脚本检查 · N8 UTXO 视图</a>'
lab = '实验尝试'

page('谁能花掉这张 8,000 聪的票？',
     '第 03 讲结尾，Alice 指着 Bob 的 W:0 付款，金额检查竟然通过了。今天给每张票加一把锁。',
     grid(u, v, w) + path('钱包签付款单', '节点核对旧票和签名', '整笔通过才换票')
     + note('下课时，你能解释为什么 Alice 的真签名也花不了 W:0，并用 C++ 证明被拒后每张旧票都还在。'),
     wallet + '　→　' + node, '第 04 讲 · ' + TITLE)

page('单签花费条件', '请指出两件东西分别来自哪里。谁能决定 W:0 要认哪把钥匙？',
     grid(tile('旧票上早就写好的锁', 'Bob 收钱时，输出记下了他压缩公钥的 20 字节指纹。节点现在从自己的 UTXO 视图中读出它。'),
          tile('本次付款带来的证明', '花票的人交出压缩公钥和签名。节点先核对公钥指纹，再用这把公钥验签。'))
     + path('33 字节压缩公钥', 'SHA-256', 'RIPEMD-160', '20 字节 HASH160')
     + note('公钥可以公开。Alice 即使抄到 Bob 的公钥，仍需要 Bob 为本次付款生成的有效签名。'))

page('签名摘要与交易标识', '假设 Alice 要签的是“含签名的整笔交易编号”。第一步该等谁？',
     path('先算 txid', '要有完整交易', '要先有签名') +
     '<div class="l4-return">↶ 如果签名又要等 txid，起点就绕回去了。</div>'
     + grid(tile('① 签字前 · sighash', '节点和钱包把约定好的字段写成字节，得到签名预映像。对这些字节做一次 SHA-256，得到本课的签名摘要。'),
            tile('② 签字后 · txid', '把公钥和签名装入交易，再对完整教学交易编码做双 SHA-256，得到交易标识。新票的编号由这个 txid 和输出序号组成。'))
     + detail('课后对照 · Bitcoin 的 txid 与 wtxid',
              'Bitcoin 的 txid 对无见证序列化做双 SHA-256，wtxid 对含见证序列化做双 SHA-256。第 06 讲再拆见证。'))

page('签名预映像', '给 Alice 的付款单划重点。如果有人改了找零，她原先的签名还应当管用吗？',
     grid(tile('哪条链、正在签哪个输入', '链标识来自验证上下文。输入从 0 编号，两张票即使都属于 Alice，也要各签自己的位置。'),
          tile('全部旧票，保持输入顺序', '逐项绑定旧票编号、从视图查得的旧金额和旧锁。把输入换序也会改变签名内容。'),
          tile('全部新票，保持输出顺序', 'B:0 是 Bob 收 60,000 聪，B:1 是 Alice 找回 39,000 聪。每项都写金额和收款锁。'))
     + note('这些字段按固定格式编码，签名栏留在预映像之外。改链、调位置或改收款人，都要重新取得授权。')
     + detail('课后对照 · SegWit v0', 'BIP143 规定自己的字段和双 SHA-256 摘要。本课的链标识及全部旧币资料是教学协议的约定。'))

page('用原始字节签，节点用同样的字节验', '如果钱包先手算了 SHA-256，再把摘要交给消息接口，会多发生哪一步？',
     grid(tile('钱包 · 持私钥', '<code>sign_message</code> 接收预映像字节。OpenSSL 在接口内部完成一次 SHA-256，再用 secp256k1 上的 ECDSA 生成签名。'),
          tile('节点 · 仅持公钥', '<code>verify_message</code> 接收节点重建的预映像、交来的签名和已匹配旧锁的公钥。两边必须认同同一串字节。'))
     + note('把已经算好的摘要传给 sign_message，会在摘要上再哈希一次。正常节点仍按原预映像验签，这次付款会被拒绝。'),
     local(2, 'crypto.hpp'))

checks = [('存在', '按编号在当前视图查旧票。'), ('无重复', '每个编号只可用一次。'),
          ('金额', '检查范围与累计额，输出总额 ≤ 输入总额。'), ('匹配旧锁', '公钥的 HASH160 等于旧票上的锁。'),
          ('签名有效', '逐个输入重建预映像，用匹配的公钥验签。')]
page('共用验证器的五道门', '先看一笔格式完整的付款。在哪一门，Alice 才会因为拿错钥匙被拦住？',
     '<ol class="l4-gates">' + ''.join(f'<li><b>{a}</b><p>{b}</p></li>' for a,b in checks) + '</ol>'
     + note('validate_tx 只读交易、链标识和当前 UTXO 视图。走完五道门，桌上的票一张也没动。')
     + detail('课后 · 进入五道门之前', '程序先校验输入和输出数量等结构边界，保证后续循环可以安全地读每个字段。'))

page('先预测第一处失败', '三张付款单，证据各有不同。用手指先选出第几道门，然后展开核对。',
     grid(tile('① 偷花 W:0', 'Alice 花 Bob 的 8,000 聪，金额够，用自己的公钥和私钥签。'),
          tile('② 签后只改 1 聪', '签好正常付款后，把给 Bob 的 60,000 改成 60,001，找零不动。'),
          tile('③ 在单上写 U:0 两次', '输入列表的两行都指向同一张仍在桌上的旧票。'))
     + detail('展开答案 · 哪道门，为什么？',
              '① 第 4 门，Alice 的公钥指纹对不上 Bob 的锁。② 第 5 门，手续费仍有 999 聪，金额过关，节点重建的签名内容已经改变。③ 第 2 门，两个引用都能查到，但同一张票只能数一次。')
     + note('拒绝任意一笔后，再看看 U:0、V:0、W:0 是否仍在原处。'))

page('只读验证与原子提交', '验完一张付款单后，如果别人抢先花了 U:0，还能照着上次的“通过”直接换票吗？',
     grid(tile('validate_tx · 检查', '读取眼前这份账本，给出结果或拒绝原因。只读检查可以重复；“刚才能花”仅针对当时的视图。'),
          tile('apply_tx · 换票', '对当前视图重新调用同一验证器。通过后在临时视图撤旧票、添新票。所有操作成功才一次提交。'))
     + path('当前账本', '重新验证', '在副本换票', '成功后提交')
     + note('程序会预先检查槽位够不够。放不下所有新票时直接拒绝，原账本仍保留每个旧编号、旧金额和旧锁。'))

page('一笔获准的付款', '现在 Alice 用自己的 U:0 付款。哪两张票从头到尾都留在桌上？',
     '<div class="l4-sum">100,000 − 60,000 − 39,000 = 1,000 聪</div>'
     + grid(tile('付款前 · 三张', 'U:0　100,000　Alice<br>V:0　20,000　Alice<br>W:0　8,000　Bob'),
            tile('付款后 · 四张', 'V:0、W:0 原样保留。<br>B:0　60,000　Bob 收款<br>B:1　39,000　Alice 找零'))
     + note('B 代指签完这笔交易后算出的 txid。手续费是差额。若再次提交原交易，第一道门已找不到 U:0。'))

page('授权验证沙盒', '先预测会停在哪道门，再运行检查。请比较提交前后的旧票、金额和锁。',
     (HERE / 'lesson_04_sandbox.html').read_text(), part='动手推演')

page('运行同一笔 C++ 付款', '从 from-zero-to-BTC 仓库根目录运行。先在纸上圈出应该消失的编号和两个新编号。',
     code('bash code/lesson-04/run.sh')
     + grid(tile('实验环境', 'C++17 编译器与 OpenSSL 3。脚本编译可运行参考实现，并执行正常付款及拒绝实验。'),
            tile('沿着文件追付款', f'{local(4,"ledger.hpp")} 声明交易、验证上下文和结果。{local(4,"ledger.cpp")} 实现检查与提交。{local(4,"lab04.cpp")} 构造付款和失败用例。'))
     + note('核对固定的手续费 1,000 聪和各张票的金额、归属。密钥与签名由库生成，每次运行的指纹和交易编号可以不同。'),
     local(4, 'run.sh'), lab)

def interface_lines():
    header = (ROOT / 'code/lesson-04/ledger.hpp').read_text()
    declarations = []
    for symbol in ('validate_tx', 'apply_tx'):
        match = re.search(r'^[ \t]*(?:ValidationResult|Result)\s+' + symbol + r'\s*\([^;{}]+\)\s*;', header, re.M)
        if not match:
            raise ValueError(f'在 ledger.hpp 中未找到 {symbol} 的声明')
        declarations.append(match.group().strip())
    return code('\n\n'.join(declarations))

page('在函数签名里找出谁能改账', '先指给同桌看：哪一个参数只准读？哪一个参数代表提交后要改变的状态？',
     interface_lines()
     + note('对同一份账本做两次 validate_tx，结果应该一致。第一次 apply_tx 成功后再提交一次，旧输入已花，应在存在性检查被拒。'),
     local(4, 'ledger.hpp') + ' · ' + local(4,'ledger.cpp'), lab)

page('用反例检验账本', '每次从独立起点开始。先预测原因，再读实验断言怎样比较失败前后的账本。',
     table(['只改变这一项', '应当看到什么'], [
         ['输出超过旧票，比如 60,000 + 40,001', '金额门拒绝，U:0 仍可用。'],
         ['签后把 Bob 的钱增加 1 聪', '金额仍够，验签门拒绝。'],
         ['两张票属于 Alice，把第一个输入的签名复制给第二个', '公钥锁匹配。签名绑定输入位置，验签门拒绝。'],
         ['签名后换到另一条教学链验证', '重新构造的预映像含另一个链标识，旧签名失效。']])
     + detail('课后 · 测量验证代价', '固定账本和交易，单独重复只读验证，用单调时钟记录总时长和次数。增加输入后比较每笔耗时，同时记录预映像字节数、签名长度与临时视图大小。'),
     local(4, 'lab04.cpp'), lab)

page('让入池与验块共用同一套检查', '同一笔付款交到两个地方，为什么一个地方查得到 U:0，另一个却可能查不到？',
     grid(tile('第 10 讲 · 检查区块', '从父块的账本出发，按区块里的交易顺序更新临时视图。后面的交易看到前面已经造成的变化。'),
          tile('第 11 讲 · 入池与模板选取', '入池在相应视图中调用共用检查，再处理池内冲突与策略。从池中选交易组成模板时还要考虑先后依赖。'))
     + note('两处都把自己的上下文交给同一个 validate_tx。下一课沿着输出上的锁追下去，看钱包怎样把收款地址还原成脚本。')
     + detail('课后 · Bitcoin Core v29.0 的检查入口',
              ref('consensus/tx_check.cpp', 'CheckTransaction') + ' · ' + ref('consensus/tx_verify.cpp', 'CheckTxInputs') + ' · ' + ref('script/interpreter.cpp', 'VerifyScript / SignatureHash') + '。Core 按不同职责分层，共识检查之外还有独立的入池策略。'),
     '<a href="../课程展示/课程大纲.md#lesson-5">第 05 讲 · 地址、脚本与交易字段对照</a>', lab)

if __name__ == '__main__':
    build(4, slides, adjacent=3, lesson_title=TITLE,
          extra_css=(HERE / 'lesson_04.css').read_text() + (HERE / 'lesson_04_sandbox.css').read_text(),
          extra_js=(HERE / 'lesson_04_sandbox.js').read_text())
