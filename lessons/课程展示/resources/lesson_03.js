(() => {
  const el = id => document.getElementById(id);
  const gates = [...document.querySelectorAll('.checks li')];
  const names = gates.map(gate => gate.textContent);
  const maxMoney = 2100000000000000;
  const fmt = n => n.toLocaleString('en-US');
  let coins, selected, sequence;

  function freshDesk() {
    coins = [
      {key:'U:0', owner:'Alice', value:100000},
      {key:'V:0', owner:'Alice', value:20000},
      {key:'W:0', owner:'Bob', value:8000}
    ];
    sequence = 0;
    selected = ['U:0'];
    el('pay').value = '60000';
    el('change').value = '39000';
  }

  function clearChecks() {
    gates.forEach((gate, i) => {
      gate.textContent = names[i];
      gate.className = '';
    });
    el('verdict').textContent = '等待提交';
  }

  function amount(id) {
    const raw = el(id).value;
    const value = Number(raw);
    return /^\d+$/.test(raw) && Number.isSafeInteger(value) && value <= maxMoney ? value : NaN;
  }

  function draft() {
    const inputs = selected.map(key => coins.find(c => c.key === key && !c.spent));
    const incoming = inputs.reduce((sum, c) => sum + (c?.value ?? 0), 0);
    const pay = amount('pay'), change = amount('change');
    return {inputs, incoming, pay, change, fee:incoming - pay - change};
  }

  function preview() {
    const {inputs, incoming, pay, change, fee} = draft();
    el('inputs').textContent = '输入　' + (selected.join(' + ') || '请先勾选卡片');
    if (!selected.length) {
      el('fee').className = '';
      el('fee').textContent = '选好输入卡片后，这里会显示手续费。';
      return;
    }
    let warning = '';
    if (inputs.includes(undefined)) warning = '输入中的旧卡已离桌';
    else if (new Set(selected).size !== selected.length) warning = '同一张卡只能计一次';
    else if (!Number.isFinite(fee) || pay + change > maxMoney) warning = '请填写范围内的非负整数聪';
    else if (fee < 0) warning = '超支 ' + fmt(-fee) + ' 聪';
    el('fee').className = warning ? 'bad' : '';
    el('fee').textContent = warning || ('输入 ' + fmt(incoming) + ' 聪 · 手续费 ' + fmt(fee) + ' 聪');
  }

  function render() {
    for (const owner of ['Alice', 'Bob']) {
      el(owner.toLowerCase()).textContent = fmt(coins.filter(c => c.owner === owner && !c.spent)
        .reduce((sum,c) => sum + c.value, 0));
    }
    el('cards').replaceChildren(...coins.map(c => {
      const button = document.createElement('button');
      const picked = selected.includes(c.key) && !c.spent;
      button.className = 'ticket ' + (c.spent ? 'spent' : c.newAt === sequence ? 'fresh' : '');
      button.disabled = Boolean(c.spent);
      button.dataset.key = c.key;
      button.setAttribute('aria-pressed', String(picked));
      const label = c.spent ? '已花' : picked ? '✓ 已选' : c.newAt === sequence ? '新增 · 可选' : '可选';
      button.innerHTML = '<code>' + c.key + '</code><strong>' + fmt(c.value) +
        '<small> 聪</small></strong><span>' + c.owner + '</span><em>' + label + '</em>';
      button.onclick = () => {
        selected = picked ? selected.filter(key => key !== c.key) : [...selected,c.key];
        clearChecks();
        render();
        el('cards').querySelector('[data-key="' + c.key + '"]').focus();
      };
      return button;
    }));
    preview();
  }

  function reset() {
    freshDesk();
    clearChecks();
    render();
  }

  async function execute(context = '') {
    const {inputs, pay, change, fee} = draft();
    const errors = [
      !inputs.length ? 'input count' : inputs.includes(undefined) ? 'missing or spent' : '',
      new Set(selected).size < selected.length ? 'duplicate input' : '',
      !Number.isFinite(fee) || pay + change > maxMoney ? 'output range' : fee < 0 ? 'overspend' : '',
      ''
    ];
    clearChecks();
    for (const [i,gate] of gates.entries()) {
      gate.textContent = names[i] + ' …';
      el('verdict').textContent = context + '正在' + names[i];
      await new Promise(resolve => setTimeout(resolve, 340));
      gate.className = errors[i] ? 'fail' : 'pass';
      gate.textContent = names[i] + (errors[i] ? ' ✕' : ' ✓');
      if (errors[i]) {
        el('verdict').textContent = context + '拒绝 · ' + errors[i] + ' · 本次提交前后桌面相同';
        return;
      }
    }
    // B、C……只是课堂显示名，真正的交易标识由 C++ 对交易字节取摘要。
    const tx = sequence < 19 ? String.fromCharCode(66 + sequence) : 'Tx' + (sequence + 1);
    sequence++;
    inputs.forEach(c => c.spent = true);
    coins.push({key:tx+':0',owner:'Bob',value:pay,newAt:sequence},
               {key:tx+':1',owner:'Alice',value:change,newAt:sequence});
    selected = [];
    render();
    el('verdict').textContent = context + 'ACCEPT · 手续费 ' + fmt(fee) + ' 聪 · 可点选 ' + tx + ':0 继续付款';
  }

  async function submit(example) {
    el('controls').disabled = true;
    try {
      if (example) reset();
      if (example === 'over') el('pay').value = '62000';
      if (example === 'dup') selected.push('U:0');
      if (example === 'replay') {
        await execute('首次付款 · ');
        selected = ['U:0'];
      }
      if (example === 'steal') {
        selected = ['W:0'];
        el('pay').value = '0';
        el('change').value = '8000';
      }
      render();
      await execute(example === 'replay' ? '首次已接受，再次提交 · ' :
                    example === 'steal' ? 'Alice 未经 Bob 授权 · ' : '');
    } finally {
      el('controls').disabled = false;
    }
  }
  el('submit').onclick = () => submit();
  el('reset').onclick = reset;
  for (const button of document.querySelectorAll('[data-case]')) {
    button.onclick = () => submit(button.dataset.case);
  }
  for (const id of ['pay','change']) el(id).oninput = () => { clearChecks(); preview(); };
  reset();
})();

// 三个区块只投影本课有关的输入输出。各钱包各自跟踪匹配的输出。
(() => {
  const el = id => document.getElementById(id);
  const coin = (key, value, owner) => ({key, value, owner});
  const blocks = [
    {height:101, inputs:[], outputs:[coin('U:0',100000,'Alice')]},
    {height:102, inputs:[], outputs:[coin('V:0',20000,'Alice'), coin('W:0',8000,'Bob')]},
    {height:103, inputs:['U:0'], outputs:[coin('B:0',60000,'Bob'), coin('B:1',39000,'Alice')]}
  ];
  const rival = {height:103, inputs:['U:0'], outputs:[coin('C:0',60000,'Carol'), coin('C:1',39000,'Alice')]};
  const fmt = n => n.toLocaleString('en-US');
  const describe = c => c.key + ' · ' + fmt(c.value) + ' 聪 · ' + c.owner;
  function update(table, block, owner) {
    for (const key of block.inputs) table.delete(key);
    for (const c of block.outputs) {
      if (!owner || owner === c.owner) table.set(c.key, c);
    }
  }
  function initial(owner) {
    const table = new Map();
    for (const block of blocks.slice(0,2)) update(table, block, owner);
    return table;
  }
  function row(title, body = '', fresh = false) {
    const box = document.createElement('div');
    box.className = fresh ? 'lab-row new' : 'lab-row';
    box.textContent = title;
    if (body) {
      const small = document.createElement('small');
      small.textContent = body;
      box.append(small);
    }
    return box;
  }
  let state, wallets, packed;
  const payment = blocks[2];
  function appendBlock(block) {
    const inputs = block.inputs.length ? 'B 花 ' + block.inputs.join('、') + ' → ' : '';
    el('block-log').append(row('#' + block.height, inputs + block.outputs.map(describe).join('；'), block === payment));
  }
  function renderStorage() {
    el('state-rows').replaceChildren(...Array.from(state.values(), c =>
      row(c.key, fmt(c.value) + ' 聪 · ' + c.owner, payment.outputs.includes(c))));
    el('wallet-rows').replaceChildren(...Array.from(wallets, ([owner, wallet]) => {
      const cards = [...wallet.values()];
      return row(owner + '　' + fmt(cards.reduce((sum,c) => sum + c.value, 0)) + ' 聪',
                 cards.map(c => c.key + ' (' + fmt(c.value) + ')').join(' + '));
    }));
    el('state-delta').textContent = packed ? '已移除 U:0；新增 B:0、B:1。' : '当前有 3 张可花卡片。';
    el('pack-block').disabled = packed;
    el('rewind-block').disabled = !packed;
    el('lookup-result').textContent = '当前链尖 #' + (packed ? 103 : 102) + '。选一种方式查 U:0。';
  }
  function resetStorage() {
    packed = false;
    state = initial();
    wallets = new Map(['Alice','Bob'].map(owner => [owner, initial(owner)]));
    el('block-log').replaceChildren();
    blocks.slice(0,2).forEach(appendBlock);
    renderStorage();
  }
  el('pack-block').onclick = () => {
    packed = true;
    appendBlock(payment);
    update(state, payment);
    for (const [owner,wallet] of wallets) update(wallet, payment, owner);
    renderStorage();
  };
  el('rewind-block').onclick = resetStorage;
  el('lookup-coin').onclick = () => {
    const c = state.get('U:0');
    el('lookup-result').textContent = '按 U:0 查一次键 → ' + (c ? '命中，' + describe(c) : '未命中，当前不能花') + '。读取旧区块 0 个。';
  };
  el('scan-blocks').onclick = () => {
    const trace = ['#0 至 #100 未出现 U:0（略）'];
    let available = false;
    for (const block of blocks.slice(0,packed ? 3 : 2)) {
      let observation = '无变化，继续查';
      if (block.outputs.some(c => c.key === 'U:0')) {available = true; observation = '找到创建，还要往后查';}
      if (block.inputs.includes('U:0')) {available = false; observation = '发现花费';}
      trace.push('#' + block.height + ' ' + observation);
    }
    el('lookup-result').textContent = trace.join(' → ') + '。到链尖才知道：' + (available ? '可花。' : '已花。');
  };
  resetStorage();

  function peerScenario(scene, step = 2) {
    el('fork-steps').hidden = scene !== 'fork';
    for (const button of el('fork-steps').children) {
      button.setAttribute('aria-pressed', String(Number(button.dataset.step) === step));
    }
    const first = initial(), second = initial();
    const trace = [];
    let tips = ['#102','#102'];
    function connect(table, block) {
      if (!block.inputs.every(key => table.has(key))) return false;
      update(table, block);
      return true;
    }
    if (scene === 'broadcast') {
      for (const table of [first,second]) connect(table,payment);
      tips = ['#103 B','#103 B'];
      trace.push('广播的是含 B 的区块。两台各查自己的 U:0，各删一行、添两行，得到相同的键和金额。');
    } else if (scene === 'tamper') {
      second.set('假:0', coin('假:0',100000,'Alice'));
      if (!first.has('假:0')) trace.push('节点 2 只在自己的表里添了假:0，再广播引用它的付款。节点 1 查不到这个键，在存在性门拒收；本地三行都保留。');
    } else if (scene === 'fork') {
      const restored = first.get('U:0');
      connect(first,payment);
      connect(second,rival);
      trace.push('① 同一父块 #102 后出现两种有效 #103。节点 1 先接 B 给 Bob，节点 2 先接 C 给 Carol。两笔都引用 U:0。');
      tips = ['#103 · B 分支','#103 · C 分支'];
      if (step >= 1) {
        for (const c of payment.outputs) first.delete(c.key);
        first.set(restored.key,restored);
        tips = ['#102 · 已撤下 B','#104 · C 分支'];
        trace.push('② C 分支接上有效 #104，累计工作量超过 B 分支。节点 1 撤下 B，移走 B:0、B:1，恢复 U:0 的 100,000 聪。');
      }
      if (step === 2) {
        connect(first,rival);
        tips = ['#104 · C 分支','#104 · C 分支'];
        trace.push('③ 节点 1 从 #102 接上 C，再接 #104。节点 2 沿 C 接 #104。这一块没有动图中的卡，两张表再次一致。');
      }
    } else {
      trace.push('没有班长。每个按钮都从共同的 #102 开始，观察双方各自相信哪些记录。');
    }
    [first,second].forEach((table,i) => {
      el(i ? 'peer-two' : 'peer-one').replaceChildren(row(tips[i]), ...Array.from(table.values(), c => row(describe(c))));
    });
    el('peer-trace').replaceChildren(...trace.map(line => {
      const p = document.createElement('p'); p.textContent = line; return p;
    }));
  }
  for (const button of el('peers-lab').querySelectorAll('[data-peer]')) {
    button.onclick = () => peerScenario(button.dataset.peer);
  }
  for (const button of el('fork-steps').children) {
    button.onclick = () => peerScenario('fork', Number(button.dataset.step));
  }
  peerScenario('');
})();
