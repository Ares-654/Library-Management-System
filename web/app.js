'use strict';
const $ = selector => document.querySelector(selector);
const all = selector => document.querySelectorAll(selector);
const shapes = {
  logo:'M12 7Q7 3 2 5v14q5-2 10 1 5-3 10-1V5q-5-2-10 2v13M16 4v7l2-1.5 2 1.5V4',
  tree:'M9 3h6v5H9zM2 16h6v5H2zM16 16h6v5h-6zM12 8v4M5 16v-4h14v4',
  shelf:'M3 4h4v16H3zM10 4h3v16h-3zM16 5l3-1 3 15-3 1z',
  list:'M8 5H5v16h14V5h-3M9 3h6v4H9zM9 12h6M9 16h5',
  help:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M9 9a3 3 0 1 1 5 2.2q-2 1-2 2.3M12 17v.1',
  power:'M12 2v9M6 5a9 9 0 1 0 12 0',
  books:'M12 6Q7 3 2 4v15q5-1 10 2 5-3 10-2V4q-5-1-10 2v15M5.5 8l3 .7M5.5 12l3 .7',
  stack:'M2 7l10-5 10 5-10 5zM2 12l10 5 10-5M2 17l10 5 10-5',
  check:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M7.5 12l3 3 6-6',
  clock:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v6l4 2',
  plus:'M5 12h14M12 5v14',minus:'M5 12h14',close:'M5 5l14 14M19 5 5 19',
  out:'M13 4H4v16h9M9 12h13m-5-5 5 5-5 5',
  in:'M11 4h9v16h-9M2 12h13m-5-5 5 5-5 5',
  trash:'M3 6h18M9 6V3h6v3M5 6l1 15h12l1-15M10 10v7M14 10v7',
  search:'M18 10.5a7.5 7.5 0 1 1-15 0 7.5 7.5 0 1 1 15 0M16 16l5 5',
  enter:'M20 5v10H4m5-5-5 5 5 5',fit:'M3 9V4h5m8 0h5v5m0 6v5h-5m-8 0H3v-5M8 9h8v6H8z',
  expand:'M4 10V4h6M4 4l6 6M14 4h6v6m0-6-6 6M4 14v6h6m-6 0 6-6m4 6h6v-6m0 6-6-6',
  link:'M2 12h20M7 7l-5 5 5 5M17 7l5 5-5 5',
  history:'M3 11a9 9 0 1 1 2 7M3 5v6h6M12 7v6l4 2'
};
function icon(name, size=18) {
  return '<svg aria-hidden="true" width="'+size+'" height="'+size+'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="'+shapes[name]+'"/></svg>';
}
all('[data-icon]').forEach(el => el.innerHTML = icon(el.dataset.icon, el.closest('.metrics') || el.classList.contains('brand') ? 24 : 18));
const escapeText = s => String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
let state, selected, view = 'tree', zoom = null, actual = 1, busy = false;
let books = new Map();
const canvas = $('#canvas'), drawing = $('#drawing');
const dialog = $('dialog');
let timer;
function toast(text) {
  $('#toast').textContent = text;
  $('#toast').hidden = false;
  clearTimeout(timer);
  timer = setTimeout(() => $('#toast').hidden = true, 3200);
}
function log(title, lines=[]) {
  const item = document.createElement('div');
  item.className = 'entry';
  item.innerHTML = '<time>'+new Date().toLocaleTimeString('zh-CN',{hour12:false})+'</time>'+
    escapeText(title)+lines.map(s=>'<p>'+escapeText(s)+'</p>').join('');
  $('#history').prepend(item);
  $('#history').scrollTop = 0;
  if ($('#history').children.length > 60) $('#history').lastChild.remove();
}

// 沿分隔键走到目标叶子。等于 keys[i] 时选 children[i+1]，与 findLeaf 一致。
function route(id) {
  const path = [];
  if (!id) return path;
  let n = state.root;
  while (n) {
    path.push(n);
    if (!n.children) break;
    let pos = 0;
    while (pos < n.keys.length && id >= n.keys[pos]) pos++;
    n = n.children[pos];
  }
  return path;
}

// 自底向上计算各子树占宽，再从根向下放置节点。兄弟子树的边界互不交叠。
function draw(focus=false) {
  if (!state || view !== 'tree') return;
  // 布局只依赖画布外框，避免滚动条出现或消失时反过来触发重绘。
  const {width:w,height:h} = canvas.getBoundingClientRect();
  if (!w || !h) return;
  const path = route(selected), nodes = [], leaves = [];
  // 窄屏改为左根右叶，按层对齐列，书号始终水平排版。
  const side=w<670, gap=side?28:34, box=44, columns=[];
  function measure(n,d) {
    n.cell = Math.max(side ? 46 : n.children ? (n === state.root ? 86 : 68) : 51,
      ...n.keys.map(k => String(k).length*9+(side?10:16)));
    n.width = n.cell*n.keys.length;
    columns[d]=Math.max(columns[d]||0,n.width);
    const sub = n.children ? n.children.reduce((sum,c)=>sum+measure(c,d+1),0) + gap*(n.children.length-1) : 0;
    n.span = Math.max(side?box:n.width,sub);
    return n.span;
  }
  const span = state.root ? measure(state.root,0) : 0;
  const offsets=[];
  let across=0;
  for(const col of columns) {
    offsets.push(across+col/2);
    across+=col+48;
  }
  const width=side?Math.max(0,across-48):span;
  const levels = Math.max(1,state.height-1);
  const step = Math.min(166,Math.max(101,(h-132)/levels));
  const height = side?span:box+(state.height-1)*step;
  const fit = state.root ? Math.min(2,(w-36)/(width+4),(h-36)/height) : 1;
  actual = zoom ?? Math.max(.8,Math.min(1,fit));
  // SVG 只包住树和留白，剩余空间交给 CSS 居中，避免分数像素溢出。
  const dw = Math.ceil((width+4)*actual+34), dh = Math.ceil(height*actual+34);
  drawing.setAttribute('width',dw);
  drawing.setAttribute('height',dh);
  const W = dw/actual,H = dh/actual;
  drawing.setAttribute('viewBox','0 0 '+W+' '+H);
  function place(n,x,d) {
    nodes.push(n);
    n.x = side?(W-width)/2+offsets[d]:x+n.span/2;
    n.y = side?x+n.span/2-box/2:(H-height)/2+d*step;
    if (n.children) {
      for (const child of n.children) {
        place(child,x,d+1);
        x += child.span+gap;
      }
    } else leaves.push(n);
  }
  if (state.root) place(state.root,side?(H-height)/2:(W-width)/2,0);
  $('#scale').textContent = Math.round(actual*100)+'%';
  $('#empty').hidden = !!nodes.length;
  $('#counts').innerHTML = '<span>树高 <b>'+state.height+'</b> 层</span><span>节点 <b>'+nodes.length+'</b> 个</span><span>叶子 <b>'+leaves.length+'</b> 个</span>';
  let edges='', links='', cards='';
  for (const n of nodes) {
    const left = n.x-n.width/2, y = n.y;
    const root = n === state.root, leaf = !n.children, hit = path.includes(n);
    const fill = leaf ? '#e1faf3' : root ? '#5955df' : '#eceeff';
    const border = leaf ? (hit?'#0b967f':'#44bba7') : root ? '#514dd1' : hit ? '#625ede' : '#999af5';
    const ink = leaf ? '#087564' : root ? '#fff' : '#4442ae';
    n.children?.forEach((c,i) => {
      const on = path.includes(c);
      const start = left+Math.max(11,Math.min(n.width-11,i*n.cell));
      const mid = (y+box+c.y)/2;
      const x1=left+n.width, x2=c.x-c.width/2, xm=(x1+x2)/2;
      const y1=y+6+(box-12)*i/n.keys.length, y2=c.y+box/2;
      const curve=side?'M'+x1+' '+y1+' C'+xm+' '+y1+' '+xm+' '+y2+' '+x2+' '+y2:
        'M'+start+' '+(y+box)+' C'+start+' '+mid+' '+c.x+' '+mid+' '+c.x+' '+c.y;
      edges += '<path d="'+curve+'" fill="none" stroke="'+(on?'#5955df':'#a9b6ce')+'" stroke-width="'+(on?2.6:1.7)+'" stroke-linecap="round" class="'+(on?'route':'')+'"/>';
    });
    cards += '<g transform="translate('+left+' '+y+')">';
    cards += '<rect width="'+n.width+'" height="44" rx="8" fill="'+fill+'" stroke="'+border+'" stroke-width="'+(hit?2:1.6)+'"/>';
    n.keys.forEach((id,i)=>{
      const active = leaf && id===selected, x=i*n.cell;
      if (i) cards += '<path d="M'+x+' 1v42" stroke="'+(root&&!leaf?'white':border)+'" opacity=".65"/>';
      cards += '<g class="key" data-id="'+id+'" tabindex="0" role="button" aria-label="查找书号 '+id+'"><title>'+
        escapeText((leaf?'':'分隔键 · ')+id+' '+books.get(id).title)+'</title><rect x="'+(x+1)+'" y="1" width="'+(n.cell-2)+'" height="42" rx="6" fill="'+(active?'#0b967f':'transparent')+'"/><text x="'+(x+n.cell/2)+'" y="27" text-anchor="middle" fill="'+(active?'white':ink)+'">'+id+'</text></g>';
    });
    cards += '</g>';
  }
  leaves.forEach((leaf,i)=>{
    const next = leaves[i+1];
    if (!next || leaf.next!==next.keys[0]) return;
    const x=side?leaf.x:leaf.x+leaf.width/2+5, y=side?leaf.y+box+5:leaf.y+box/2;
    const length=side?next.y-y-5:next.x-next.width/2-x-5;
    links += '<path transform="translate('+x+' '+y+') rotate('+(side?90:0)+')" d="M0 0H'+length+'m-5 -4 5 4-5 4M5 -4l-5 4 5 4" fill="none" stroke="#2aa991" stroke-width="1.6" stroke-linejoin="round"/>';
  });
  drawing.innerHTML = edges+links+cards;
  if (focus && path.length) {
    const leaf=path.at(-1);
    canvas.scrollLeft=leaf.x*actual-canvas.clientWidth/2;
    canvas.scrollTop=side?(leaf.y+box/2)*actual-canvas.clientHeight/2:(leaf.y+box)*actual-canvas.clientHeight+32;
  }
  $('#fit').onclick = ()=>{zoom=Math.max(.001,fit);draw();};
}
function scale(value) {
  const x=(canvas.scrollLeft+canvas.clientWidth/2)/canvas.scrollWidth;
  const y=(canvas.scrollTop+canvas.clientHeight/2)/canvas.scrollHeight;
  zoom=Math.min(3,Math.max(.05,value));
  draw();
  canvas.scrollLeft=x*canvas.scrollWidth-canvas.clientWidth/2;
  canvas.scrollTop=y*canvas.scrollHeight-canvas.clientHeight/2;
}
$('#plus').onclick=()=>scale(actual*1.2);
$('#minus').onclick=()=>scale(actual/1.2);
$('#scale').onclick=()=>scale(1);
$('#expand').onclick=async()=>{
  const tree=$('#tree');
  if (document.fullscreenElement) await document.exitFullscreen();
  else if (tree.requestFullscreen) await tree.requestFullscreen();
  else tree.classList.toggle('full');
  zoom=null;
  draw(true);
};
new ResizeObserver(()=>draw(true)).observe(canvas,{box:'border-box'});
let drag;
canvas.onpointerdown=e=>{
  if(e.pointerType!=='mouse'||e.button!==0)return;
  drag={x:e.clientX,y:e.clientY,left:canvas.scrollLeft,top:canvas.scrollTop};
};
canvas.onpointermove=e=>{
  if(!drag || !(e.buttons&1))return;
  if(Math.abs(e.clientX-drag.x)+Math.abs(e.clientY-drag.y)<5)return;
  canvas.setPointerCapture(e.pointerId);
  canvas.scrollLeft=drag.left+drag.x-e.clientX;
  canvas.scrollTop=drag.top+drag.y-e.clientY;
};
canvas.onpointerup=canvas.onpointercancel=()=>drag=null;
drawing.onclick=e=>{
  const key=e.target.closest('[data-id]');
  if(key) search(key.dataset.id);
};
drawing.onkeydown=e=>{
  if(e.key==='Enter'||e.key===' '){e.preventDefault();search(e.target.dataset.id);}
};
$('#search').onsubmit=e=>{
  e.preventDefault();
  search($('#search input').value.trim());
};

// 小书封为各书号生成不同配色的索引图案。
function cover(id) {
  const color=['#237b85','#393d90','#1764aa','#824666'][id%4];
  return '<div class="cover" aria-hidden="true"><svg viewBox="0 0 80 104"><rect width="80" height="104" fill="'+color+'"/><path d="M6 0v104" stroke="#ffffff47"/><path d="M0 0h4v104H0" fill="#0002"/><g fill="none" stroke="#b6dfff" opacity=".86">'+
    [0,1,2,3,4,5,6].map(i=>'<ellipse cx="'+(44+i*2)+'" cy="'+(59+i*6)+'" rx="46" ry="20" transform="rotate(-35 44 60)"/>').join('')+
    '</g><circle cx="55" cy="42" r="8" fill="#ffc66d"/><path stroke="white" stroke-width="3" d="M14 14h37m-37 7h23"/></svg></div>';
}
function detail() {
  const b=books.get(selected);
  $('#details').innerHTML='<h2>'+icon('books',20)+'图书详情</h2>'+(b?
    '<div class="detail">'+cover(b.id)+'<div class="info"><div class="row"><h3>'+escapeText(b.title)+'</h3><span class="tag">书号 '+b.id+'</span></div><p>'+escapeText(b.author)+'</p>'+
    '<div class="stock"><span>可借 <b>'+b.available+'</b> 本</span><span>总库存 <b>'+b.total+'</b> 本</span><span>已借出 <b>'+b.loans.length+'</b> 本</span></div></div></div>'+
    b.loans.map(l=>'<p class="muted">书证号 '+escapeText(l.reader)+'　约定归还 '+l.due+'</p>').join(''):
    '<p class="muted">点击树中的书号查看图书与在借记录。</p>');
}
function table() {
  const loans=view==='loans';
  $('#tableTitle').textContent=loans?'借阅记录':'全部图书';
  $('#filter').placeholder=loans?'书号、书名或书证号':'书号、书名或作者';
  const headers=loans?['书号','书名','书证号','约定归还日期','操作']:['书号','书名','作者','总库存','可借阅','已借出','操作'];
  $('thead').innerHTML='<tr>'+headers.map(s=>'<th>'+s+'</th>').join('')+'</tr>';
  const q=$('#filter').value.trim().toLowerCase();
  let rows='';
  for(const b of state.books) {
    for(const loan of loans?b.loans:[null]) {
      const cells=loan?[b.title,loan.reader,loan.due]:[b.title,b.author,b.total,b.available,b.loans.length];
      if(![b.id,cells[0],cells[1]].join(' ').toLowerCase().includes(q))continue;
      rows+='<tr><td><button class="text" data-id="'+b.id+'">'+b.id+'</button></td>'+
        cells.map(v=>'<td>'+escapeText(v)+'</td>').join('')+'<td><button class="text" data-id="'+b.id+'" data-reader="'+escapeText(loan?.reader||'')+'">'+(loans?'归还':'查看索引')+'</button></td></tr>';
    }
  }
  $('tbody').innerHTML=rows||'<tr><td colspan="'+headers.length+'" class="muted">'+(q?'没有匹配的记录。':loans?'暂无在借记录。':'暂无图书。')+'</td></tr>';
}
$('tbody').onclick=e=>{
  const b=e.target.closest('button');
  if(!b)return;
  if(b.dataset.reader) edit('return',b.dataset.id,b.dataset.reader);
  else search(b.dataset.id);
};
$('#filter').oninput=table;
function show(next) {
  view=next;
  all('nav button').forEach(btn=>{
    const active=btn.dataset.view===view;
    btn.classList.toggle('active',active);
    btn.setAttribute('aria-pressed',String(active));
  });
  $('#tree').hidden=view!=='tree';
  $('#tableView').hidden=view==='tree';
  if(view==='tree')draw(true);
  else table();
  detail();
}
all('nav button').forEach(btn=>btn.onclick=()=>{
  $('#filter').value='';
  if(state)show(btn.dataset.view);
});
function render(data,id) {
  state=data;
  books=new Map(state.books.map(b=>[b.id,b]));
  // 注销后优先定位相邻记录，便于观察原位置的借位或合并。
  selected=books.has(id)?id:id?(state.books.find(b=>b.id>id)??state.books.at(-1))?.id:state.books[0]?.id;
  $('#order').textContent=state.order+' 阶';
  $('#types').textContent=books.size;
  $('#total').textContent=state.total;
  $('#available').textContent=state.total-state.borrowed;
  $('#borrowed').textContent=state.borrowed;
  $('#warning').hidden=state.saved;
  if(!state.saved) {
    $('#warning').innerHTML='存档写入失败，修改暂存在内存中。请检查目录权限后重试。<button>重新保存</button>';
    $('#warning button').onclick=async()=>{
      const data=await request({op:'save'});
      if(data){render(data,selected);if(data.saved)toast('保存成功');}
    };
  }
  show('tree');
}
function offline(message) {
  $('#status').textContent='已断开';
  $('#status').className='';
  $('#warning').hidden=false;
  $('#warning').textContent=message;
  all('main button, main input, #exit').forEach(el=>el.disabled=true);
}
async function request(params) {
  if(busy||!state)return;
  busy=true;
  $('#submit').disabled=true;
  try {
    const res=await fetch('/api/action',{method:'POST',headers:{'Content-Type':'application/json'},
      body:JSON.stringify({...params,version:state.version})});
    const data=await res.json();
    if(!res.ok||data.error)throw Error(data.error||'操作失败，请刷新重试。');
    return data;
  } catch(err) {
    const msg=err instanceof TypeError?'连接中断，请重新启动网页版并核对存档。':err.message;
    if(dialog.open)$('#error').textContent=msg;
    else {toast(msg);log('操作未完成',[msg]);}
  } finally {
    busy=false;
    $('#submit').disabled=false;
  }
}
async function search(id) {
  if(!/^[0-9]+$/.test(id)||+id<=0||+id>2147483647)return toast('请输入有效的正整数书号。');
  const data=await request({op:'search',id});
  if(!data)return;
  render(data,+id);
  const keys=route(+id).map(n=>'[ '+n.keys.join(' | ')+' ]').join(' → ');
  log('查找 '+selected+'《'+books.get(selected).title+'》',[keys]);
}
const titles={add:'采编入库',borrow:'借阅',return:'归还',remove:'注销图书',help:'使用说明',stop:'退出系统'};
let operation;
function field(label,name,placeholder='',value='',extra='') {
  return '<label>'+label+'<input required name="'+name+'" placeholder="'+placeholder+'" value="'+escapeText(value)+'" '+extra+'></label>';
}
function edit(op,id,reader='') {
  if(busy||dialog.open)return;
  operation=op;
  $('#dialogTitle').textContent=titles[op];
  $('#submit').className=op==='remove'?'danger':'primary';
  $('#submit').textContent=op==='help'?'知道了':op==='stop'?'退出系统':'确认'+(op==='add'?'入库':op==='remove'?'注销':titles[op]);
  $('#cancel').hidden=op==='help';
  $('#error').textContent='';
  const fields=$('#fields');
  if(op==='help') {
    fields.innerHTML='<p>输入书号或点击节点中的数字，高亮路径会从根节点通向目标叶子。遇到相同的分隔键时，沿右侧分支查找。</p><p>双向箭头表示相邻叶子的前后指针。可拖动画布，使用加减号缩放，或点击适应窗口查看整棵树。</p><p>已有书号入库会增加库存。借阅和归还只改变库存与在借记录。尚有副本在借时无法注销。</p><p>两个版本共用 data.txt。切换至终端前，请点击右上角电源按钮退出。</p>';
  } else if(op==='stop') {
    fields.innerHTML='<p>即将关闭本地服务，所有已打开的网页都会断开。再次使用时，请重新运行启动网页版.bat。</p>';
  } else {
    fields.innerHTML=field('书号','id','输入正整数书号',id??(op==='add'?'':selected??''),'inputmode="numeric" pattern="[0-9]+" maxlength="10"')+
      '<p id="preview"></p>'+
      (op==='add'?'<div id="metadata">'+field('书名','title','输入书名')+field('作者','author','输入作者')+'</div>'+field('新增数量','quantity','输入正整数',1,'inputmode="numeric" pattern="[0-9]+" maxlength="10"'):'')+
      (op==='borrow'||op==='return'?field('书证号','reader','输入读者书证号',reader,'maxlength="31"'):'')+
      (op==='borrow'?field('约定归还日期','due','YYYY-MM-DD','','maxlength="10"'):'');
    const input=$('[name=id]');
    function preview() {
      const b=books.get(+input.value);
      $('#preview').textContent=b?'《'+b.title+'》 · '+b.author+'　可借 '+b.available+' / '+b.total+
        (op==='add'?'，将补充库存。':op==='remove'?'，将清除全部库存及书目。':''):
        op==='add'?'使用新书号登记图书。':'请输入已登记的书号。';
      if(op==='add') {
        $('#metadata').hidden=!!b;
        all('#metadata input').forEach(el=>el.disabled=!!b);
      }
    }
    input.oninput=preview;
    preview();
  }
  dialog.showModal();
  if($('[name=id]'))$('[name=id]').select();
}
all('[data-op]').forEach(btn=>btn.onclick=()=>{if(state)edit(btn.dataset.op);});
$('#help').onclick=()=>edit('help');
$('#exit').onclick=()=>state?.saved?edit('stop'):toast('请先重新保存存档。');
$('#cancel').onclick=$('#close').onclick=()=>{if(!busy)dialog.close();};
dialog.oncancel=e=>{if(busy)e.preventDefault();};
$('#editor').onsubmit=async e=>{
  e.preventDefault();
  if(operation==='help')return dialog.close();
  const form=Object.fromEntries(new FormData(e.target));
  const id=Number(form.id),before=books.get(id);
  const data=await request({...form,op:operation});
  if(!data)return;
  dialog.close();
  if(data.stopped)return offline('服务已退出，可以关闭本页。');
  render(data,id);
  const after=books.get(id);
  const event=operation==='add'?(before?'补充库存':'新书入库'):titles[operation];
  const msg=event+'成功 · '+id+'《'+(after||before).title+'》';
  const changes='可借 '+(before?.available||0)+' → '+(after?.available||0)+'　总库存 '+(before?.total||0)+' → '+(after?.total||0);
  const lines=[changes];
  if(form.reader)lines.push('书证号 '+form.reader+(form.due?'　约定归还 '+form.due:''));
  log(msg,[...lines,...data.trace]);
  toast(msg+'　'+changes);
};
async function start() {
  try {
    const res=await fetch('/api/state');
    const data=await res.json();
    $('#status').textContent='本地运行';
    $('#status').className='online';
    render(data);
    log('已载入 '+books.size+' 种图书，共 '+data.total+' 本',
      ['已建立 '+data.order+' 阶 B+ 树索引，树高 '+data.height+' 层。']);
  } catch(err) {
    console.error(err);
    offline('请通过「启动网页版.bat」打开系统，并保持服务窗口运行。');
  }
}
start();
