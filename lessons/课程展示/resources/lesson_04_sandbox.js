;(() => {
  const desk = document.getElementById('l4-sandbox');
  const get = name => desk.querySelector('#l4-' + name);
  const gates = [...get('gates').children];
  const lock = {Alice: 'a17c…', Bob: 'b082…', Mallory: 'e491…'};
  const maximum = 2100000000000000;
  const fmt = n => n.toLocaleString('en-US');
  const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
  const pace = window.matchMedia('(prefers-reduced-motion: reduce)').matches ? 0 : 310;
  let notes, selected, completed, revision = 0;

  function gate(index, state, label) {
    gates[index].dataset.state = state;
    gates[index].querySelector('span').textContent = label;
  }

  function clear() {
    revision++;
    gates.forEach((_, i) => gate(i, 'wait', '待检查'));
    get('verdict').textContent = '先预测能过几关，再提交付款单。';
  }

  function showInputs() {
    get('inputs').textContent = '输入　' + (selected.join(' + ') || '请点选纸条');
  }

  function showNotes() {
    get('notes').replaceChildren(...notes.map(note => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.dataset.note = note.id;
      btn.dataset.state = note.spent ? 'spent' : note.fresh ? 'new' : 'available';
      btn.disabled = Boolean(note.spent);
      const picked = !note.spent && selected.includes(note.id);
      btn.setAttribute('aria-pressed', String(picked));
      const status = note.spent ? '已花' : picked ? '✓ 已选' : note.fresh ? '新增' : '可选';
      for (const [tag, value] of [['code', note.id], ['strong', fmt(note.value) + ' 聪'],
                                 ['span', status], ['small', '🔒 ' + note.owner + ' 的锁 · ' + lock[note.owner]]]) {
        const child = document.createElement(tag);
        child.textContent = value;
        btn.appendChild(child);
      }
      btn.onclick = () => {
        selected = picked ? selected.filter(id => id !== note.id) : [...selected, note.id];
        clear();
        showNotes();
        get('notes').querySelector('[data-note="' + note.id + '"]').focus();
      };
      return btn;
    }));
    showInputs();
  }

  function reset() {
    notes = [
      {id:'U:0', owner:'Alice', value:100000},
      {id:'V:0', owner:'Alice', value:20000},
      {id:'W:0', owner:'Bob', value:8000}
    ];
    selected = ['U:0'];
    completed = 0;
    get('pay').value = '60000';
    get('change').value = '39000';
    get('key').value = 'Alice';
    get('tamper').value = 'none';
    clear();
    showNotes();
  }

  function amount(raw) {
    const n = Number(raw);
    return /^\d+$/.test(raw) && Number.isSafeInteger(n) && n <= maximum ? n : NaN;
  }

  // 每个输入的模拟签名保留签署时的完整字段。屏幕上的缩写不参与比较。
  function message(tx, i, oldCoins) {
    const previous = oldCoins.map((coin, j) => [tx.ids[j], coin.value, coin.owner]);
    return JSON.stringify([tx.chain, i, previous, tx.outputs]);
  }

  function makePayment() {
    const tx = {chain:'课堂链 A', ids:[...selected], outputs:[
      {owner:'Bob', value:amount(get('pay').value)},
      {owner:'Alice', value:amount(get('change').value)}
    ]};
    const signer = get('key').value;
    const oldCoins = tx.ids.map(id => notes.find(note => note.id === id && !note.spent));
    const proofs = oldCoins.every(Boolean)
      ? oldCoins.map((_, i) => ({signer, signed:message(tx, i, oldCoins)}))
      : [];
    switch (get('tamper').value) {
      case 'recipient': tx.outputs[0].owner = 'Mallory'; break;
      case 'amount': tx.outputs[0].value++; break;
      case 'chain': tx.chain = '课堂链 B'; break;
    }
    return {tx, proofs};
  }

  async function validate(payment, token, prefix) {
    const {tx, proofs} = payment;
    const inputs = tx.ids.map(id => notes.find(note => note.id === id && !note.spent));
    const incoming = inputs.reduce((sum, note) => sum + (note?.value || 0), 0);
    const outgoing = tx.outputs.reduce((sum, output) => sum + output.value, 0);
    const fee = incoming - outgoing;
    const wrongLock = inputs.find((note, i) => note && note.owner !== proofs[i]?.signer);
    const changeReason = {recipient:'Bob 换成了 Mallory', amount:'付款增加了 1 聪', chain:'签在课堂链 A，现在按课堂链 B 验证'};
    const decisions = [
      () => !inputs.length ? '付款单还没有输入' : inputs.includes(undefined) ? tx.ids[inputs.indexOf(undefined)] + ' 已花，桌上找不到' : '',
      () => new Set(tx.ids).size < tx.ids.length ? '同一张纸条 ' + tx.ids.find((id, i) => tx.ids.indexOf(id) < i) + ' 被填了两次' : '',
      () => !Number.isSafeInteger(outgoing) || outgoing > maximum || incoming > maximum ? '每项金额和合计都要是范围内的整数聪' : fee < 0 ? '输出比输入多 ' + fmt(-fee) + ' 聪' : '',
      () => wrongLock ? wrongLock.id + ' 锁住 ' + lock[wrongLock.owner] + '，出示的公钥对应 ' + lock[proofs[inputs.indexOf(wrongLock)].signer] : '',
      () => inputs.every((_, i) => proofs[i].signed === message(tx, i, inputs)) ? '' : changeReason[get('tamper').value] + '，签名对应的内容已改变'
    ];
    const ok = ['✓ 都可花','✓ 各用一次','✓ 手续费 ' + fmt(fee) + ' 聪','✓ 每把锁都匹配','✓ 授权内容相同'];
    gates.forEach((_, i) => gate(i, 'wait', '待检查'));
    for (let i = 0; i < decisions.length; i++) {
      gate(i, 'active', '检查中…');
      get('verdict').textContent = prefix + '节点正在检查第 ' + (i + 1) + ' 关。';
      await delay(pace);
      if (token !== revision) return false;
      const error = decisions[i]();
      if (error) {
        gate(i, 'fail', '✕ 拒绝');
        get('verdict').textContent = prefix + '第 ' + (i + 1) + ' 关拒绝：' + error + '。真实账本保持原样。';
        return false;
      }
      gate(i, 'pass', ok[i]);
    }
    const label = completed < 25 ? String.fromCharCode(66 + completed) : 'Tx' + (completed + 1);
    completed++;
    inputs.forEach(coin => {coin.spent = true;});
    notes.push(...tx.outputs.map((out, i) => ({id:label + ':' + i, ...out, fresh:true})));
    selected = [];
    showNotes();
    get('verdict').textContent = prefix + '五关通过。划掉 ' + tx.ids.join('、') + '，放入 ' + label + ':0 和 ' + label + ':1。手续费 ' + fmt(fee) + ' 聪。';
    return true;
  }

  async function run(example) {
    if (example) reset();
    if (example === 'steal') get('key').value = 'Mallory';
    if (example === 'redirect') get('tamper').value = 'recipient';
    if (example === 'duplicate') selected.push('U:0');
    showInputs();
    const token = ++revision;
    const payment = makePayment();
    const accepted = await validate(payment, token, example === 'replay' ? '第一次提交 · ' : '');
    if (example === 'replay' && accepted) {
      await delay(pace * 2);
      if (token !== revision) return;
      selected = [...payment.tx.ids];
      showInputs();
      await validate(payment, token, '第一次已接受。同一签单再次提交 · ');
    }
  }

  get('submit').onclick = () => run();
  get('reset').onclick = reset;
  desk.querySelectorAll('[data-example]').forEach(btn => {
    btn.onclick = () => run(btn.dataset.example);
  });
  for (const name of ['pay', 'change', 'key', 'tamper']) {
    get(name).addEventListener('input', clear);
    get(name).addEventListener('change', clear);
  }
  reset();
})();
