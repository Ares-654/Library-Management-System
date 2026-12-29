// 只用 Node.js 内置模块。HTTP 层负责本机访问与命令传递，库存和树始终由 C++ 管理。
'use strict';
const http = require('node:http');
const fs = require('node:fs');
const path = require('node:path');
const { spawn, spawnSync } = require('node:child_process');
const readline = require('node:readline');

process.chdir(path.dirname(__dirname));
const exe = path.join(__dirname, 'bridge.exe');
const sources = ['base.cpp', 'insert_delete.cpp', 'main.cpp'];
if (!fs.existsSync(exe) || [...sources, 'base.h', 'web/bridge.h'].some(
    file => fs.statSync(file).mtimeMs > fs.statSync(exe).mtimeMs)) {
    console.log('正在编译网页版 C++ 程序…');
    const result = spawnSync('g++', ['-std=c++11', '-O2', '-static', '-s', '-DLIBRARY_WEB',
        ...sources, '-o', exe], { stdio: 'inherit' });
    if (result.status !== 0) {
        console.error('编译失败，请确认已安装 MinGW g++ 并加入 PATH。');
        process.exit(1);
    }
}

const worker = spawn(exe, [], { stdio: ['pipe', 'pipe', 'inherit'] });
let state, pending, origin;
let version = 0;
let trace = [];
const files = {
    '/': ['index.html', 'text/html'],
    '/style.css': ['style.css', 'text/css'],
    '/app.js': ['app.js', 'text/javascript']
};
function reply(res, code, value) {
    res.writeHead(code, { 'Content-Type': 'application/json; charset=utf-8' });
    res.end(JSON.stringify(value));
}

const server = http.createServer(async (req, res) => {
    res.setHeader('Cache-Control', 'no-store');
    res.setHeader('Content-Security-Policy', "default-src 'self'; style-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'");
    res.setHeader('X-Content-Type-Options', 'nosniff');
    if ('http://' + req.headers.host !== origin) return reply(res, 403, {});
    if (req.url === '/favicon.ico') {
        res.writeHead(204);
        return res.end();
    }
    if (req.method === 'GET' && Object.hasOwn(files, req.url)) {
        const [file, mime] = files[req.url];
        return fs.readFile(path.join(__dirname, file), (error, data) => {
            if (error) return reply(res, 404, {});
            res.writeHead(200, { 'Content-Type': mime + '; charset=utf-8' });
            res.end(data);
        });
    }
    if (req.method === 'GET' && req.url === '/api/state') return reply(res, 200, state);
    if (req.method !== 'POST' || req.url !== '/api/action') return reply(res, 404, {});
    if (req.headers.origin !== origin || req.headers['content-type'] !== 'application/json')
        return reply(res, 403, { error: '仅允许在本地网页中操作。' });
    try {
        let body = '';
        req.setEncoding('utf8');
        for await (const part of req) {
            body += part;
            if (body.length > 4096) return reply(res, 413, { error: '输入太长。' });
        }
        const data = JSON.parse(body);
        if (pending) return reply(res, 409, { error: '正在处理其他操作，请稍后重试。' });
        if (data.version !== version) return reply(res, 409, { error: '馆藏已在另一页面更新，请刷新后重试。' });
        if (data.op === 'stop' && state.saved) {
            reply(res, 200, { stopped: true });
            stop();
            return;
        }
        const fields = ['op', 'id', 'title', 'author', 'quantity', 'reader', 'due'];
        const line = fields.map(key => {
            const field = String(data[key] ?? '').trim();
            if (/[\x00-\x1f]/.test(field)) throw Error();
            return field.replace(/[\\|]/g, '\\$&');
        }).join('|');
        if (Buffer.byteLength(line) > 1900) throw Error();
        pending = { res, op: data.op };
        worker.stdin.write(line + '\n');
    } catch {
        reply(res, 400, { error: '输入过长或包含无法识别的字符。' });
    }
});

// 每条命令的算法提示在 JSON 之前，按原顺序交给页面。
readline.createInterface({ input: worker.stdout, crlfDelay: Infinity }).on('line', line => {
    if (line.startsWith('[B+树]')) return trace.push(line.slice(5).trim());
    if (!line.startsWith('@')) return console.log(line);
    const snapshot = JSON.parse(line.slice(1));
    if (!state) {
        server.listen(0, '127.0.0.1', () => {
            origin = 'http://127.0.0.1:' + server.address().port;
            console.log('图书管理系统已启动  ' + origin + '\n使用时请保留本窗口，退出请按 Ctrl+C。');
            if (!process.argv.includes('--no-open')) {
                spawn('rundll32.exe', ['url.dll,FileProtocolHandler', origin], { stdio: 'ignore' })
                    .on('error', () => console.log('请在浏览器中手动打开以上地址。'));
            }
        });
    } else if (!snapshot.error && pending.op !== 'search') {
        version++;
    }
    state = { ...snapshot, version, error: '' };
    if (pending) reply(pending.res, 200, { ...snapshot, version, trace });
    pending = null;
    trace = [];
});
function stop() {
    server.close();
    worker.stdin.end();
}
process.on('SIGINT', stop);
process.on('SIGTERM', stop);
worker.on('error', error => console.error(error.message));
worker.stdin.on('error', error => console.error(error.message));
worker.on('close', code => {
    if (pending) reply(pending.res, 500, { error: 'C++ 程序已退出，请重新启动。' });
    server.close();
    process.exitCode = code === 0 ? 0 : 1;
});
