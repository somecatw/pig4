'use strict';

// Loaded by the window and again by classic workers, like Emscripten's loader.
function increment(module, memory) {
  const values = new Int32Array(memory.buffer);
  if (Atomics.wait(values, 1, 1, 0) !== 'not-equal') throw Error('Atomics.wait');
  return new WebAssembly.Instance(module, {env: {memory}}).exports.increment();
}

if (typeof document !== 'undefined') {
  const el = id => document.getElementById(id);
  const checks = {};
  const labels = {
    isolation: '跨源隔离', sab: 'SharedArrayBuffer', workers: 'Worker 加载',
    atomic: 'WASM 原子加法', basic: '单线程 WASM', data: '资源包 .data',
    gl: 'WebGL 2', db: 'IndexedDB 存档'
  };
  for (const [id, label] of Object.entries(labels)) {
    const row = document.createElement('div');
    row.className = 'line';
    const title = document.createElement('span');
    title.textContent = label;
    const value = document.createElement('b');
    value.textContent = '检测中…';
    row.append(title, value);
    el('tests').append(row);
    checks[id] = value;
  }
  function result(id, state, text) {
    checks[id].dataset.state = state;
    checks[id].textContent = text;
  }
  function bounded(task) {
    let timer;
    const timeout = new Promise((_, reject) => {
      timer = setTimeout(() => reject(Error('等待超时')), 10000);
    });
    return Promise.race([task, timeout]).finally(() => clearTimeout(timer));
  }
  async function check(id, test) {
    try {
      result(id, 'ok', await bounded(test()));
    } catch (error) {
      result(id, 'fail', String(error).slice(0, 150));
    }
  }

  async function resource(path) {
    const response = await fetch(path);
    if (!response.ok) throw Error(path + ' · HTTP ' + response.status);
    return response;
  }
  async function basic() {
    const response = await resource('./basic.wasm');
    const mime = response.headers.get('content-type') || '无 MIME';
    const module = await WebAssembly.compile(await response.arrayBuffer());
    if (new WebAssembly.Instance(module).exports.add(19, 23) !== 42) throw Error('计算错误');
    return '通过 · ' + mime;
  }
  async function data() {
    const bytes = new Uint8Array(await (await resource('./probe.data')).arrayBuffer());
    if (bytes.join() !== '80,73,71,52,0,1,128,255') throw Error('内容不符 · ' + bytes.length + ' B');
    return '逐字节校验通过';
  }
  async function graphics() {
    const canvas = document.createElement('canvas');
    canvas.width = canvas.height = 2;
    const gl = canvas.getContext('webgl2');
    if (!gl) throw Error('无法创建上下文');
    try {
      gl.clearColor(0, 1, 0, 1);
      gl.clear(gl.COLOR_BUFFER_BIT);
      const pixel = new Uint8Array(4);
      gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
      if (pixel.join() !== '0,255,0,255') throw Error('像素校验失败');
      return '绘制与回读通过';
    } finally {
      gl.getExtension('WEBGL_lose_context')?.loseContext();
    }
  }

  function storage() {
    return new Promise((resolve, reject) => {
      const open = indexedDB.open('pig4-toy-probe-v1', 1);
      open.onupgradeneeded = () => open.result.createObjectStore('check');
      open.onerror = () => reject(open.error);
      open.onblocked = () => reject(Error('数据库被占用'));
      open.onsuccess = () => {
        const db = open.result;
        const tx = db.transaction('check', 'readwrite');
        const store = tx.objectStore('check');
        const previous = store.get('marker');
        const marker = Date.now();
        store.put(marker, 'marker');
        const current = store.get('marker');
        tx.onabort = () => reject(tx.error || Error('事务中止'));
        tx.oncomplete = () => {
          if (current.result !== marker) reject(Error('读回不一致'));
          else resolve(previous.result ? '读写通过 · 找到旧标记' : '读写通过 · 首次标记');
        };
        db.close();
      };
    });
  }

  function message(worker, payload) {
    return bounded(new Promise((resolve, reject) => {
      worker.onerror = event => reject(Error(event.message || 'Worker 脚本加载失败'));
      worker.onmessageerror = () => reject(Error('Worker 消息解码失败'));
      worker.onmessage = ({data}) => data.error ? reject(Error(data.error)) : resolve(data);
      if (payload) worker.postMessage(payload);
    }));
  }

  async function threads(isolated, sab) {
    const pool = [];
    const count = isolated && sab ? 8 : 1;
    let ready = 0;
    try {
      await Promise.all(Array.from({length: count}, async () => {
        const worker = new Worker('./probe.worker.js');
        pool.push(worker);
        if (!(await message(worker)).ready) throw Error('启动应答错误');
        ready++;
      }));
      result('workers', 'ok', ready + ' / ' + count + ' · importScripts');
      if (!isolated || !sab) {
        result('atomic', 'skip', '跳过 · 无共享环境');
        return;
      }
      await check('atomic', async () => {
        const response = await resource('./atomic.wasm');
        const module = await WebAssembly.compile(await response.arrayBuffer());
        // Same maximum as the game. Allocate only one 64 KiB page for this test.
        const memory = new WebAssembly.Memory({initial: 1, maximum: 32768, shared: true});
        const replies = await Promise.all(pool.map(worker => message(worker, {module, memory})));
        const previous = replies.map(reply => reply.before).sort((a,b) => a - b);
        const final = Atomics.load(new Int32Array(memory.buffer), 0);
        if (final !== count || previous.some((value, i) => value !== i)) throw Error('原子计数不符');
        return '通过 · 0 → ' + final;
      });
    } catch (error) {
      result('workers', 'fail', ready + ' / ' + count + ' · ' + String(error).slice(0, 120));
      result('atomic', 'skip', '跳过 · Worker 未就绪');
    } finally {
      for (const worker of pool) worker.terminate();
    }
  }

  async function run() {
    const isolated = window.crossOriginIsolated === true;
    const sab = typeof SharedArrayBuffer === 'function';
    const device = [window === window.top ? '顶层页面' : '嵌入页面',
      isSecureContext ? '安全上下文' : '非安全上下文',
      innerWidth + '×' + innerHeight, '触点 ' + navigator.maxTouchPoints,
      '逻辑核 ' + (navigator.hardwareConcurrency || '?')].join(' · ');
    el('device').textContent = device;
    el('headline').textContent = '正在检测运行环境…';
    el('hint').textContent = '加载本地资源并验证跨线程通信';
    result('isolation', isolated ? 'ok' : 'fail', 'crossOriginIsolated = ' + String(isolated));
    result('sab', sab ? 'ok' : 'fail', sab ? '可用' : '不可用');
    await Promise.all([threads(isolated, sab), check('basic', basic), check('data', data),
                       check('db', storage), check('gl', graphics)]);
    const ok = id => checks[id].dataset.state === 'ok';
    const threaded = ok('atomic');
    el('headline').textContent = threaded ? '多线程 WASM 验证通过' : '多线程 WASM 未通过';
    el('headline').dataset.state = threaded ? 'ok' : 'fail';
    const issues = [];
    if (!isolated || !sab) issues.push('当前多线程游戏会在启动检查处停止');
    else if (!threaded) issues.push('检查 Worker 与共享内存测试');
    if (!ok('basic') || !ok('data')) issues.push('检查文件白名单、路径与 WASM 策略');
    if (!ok('db')) issues.push('本地存档有风险');
    if (!ok('gl')) issues.push('需测试软件绘制');
    el('hint').textContent = issues.length ? issues.join('。') + '。' : '基础能力可用，仍需用完整游戏测试内存和性能。';
    el('report').textContent = ['PIG4 · Toy probe 01', device, el('headline').textContent,
      ...Object.entries(labels).map(([id, name]) => name + '  ' + checks[id].textContent),
      el('hint').textContent].join('\n');
    el('copy').disabled = false;
  }

  el('copy').onclick = async () => {
    try {
      await navigator.clipboard.writeText(el('report').textContent);
      el('copy').textContent = '已复制';
    } catch {
      el('details').open = true;
      el('copy').textContent = '请手动复制下方报告';
      el('report').scrollIntoView({block: 'nearest'});
    }
  };
  el('retry').disabled = false;
  el('retry').onclick = () => location.reload();
  run().catch(error => { el('headline').textContent = '检测中断'; el('hint').textContent = String(error); });
}
