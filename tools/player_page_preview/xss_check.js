// Script-injection check for the player page preview (tools/player_page_preview, #462): with every text field of the
// characters set to HTML and script (scripts/check_player_page_xss.sh), opens a tab (?only=<tab>), clicks every button and
// reports, in a hidden <pre id="xss-report">, any of it that became markup (data-xss) or ran (window.__xj).
(function(){
const q=new URLSearchParams(location.search);
try{ localStorage.clear(); if(q.get('shown')) localStorage.setItem('shown',q.get('shown')); }catch(e){}
const P=k=>"');window.__xj=(window.__xj||'')+' "+k+"';//\"'><i data-xss="+k+"></i>";
__live.feed=[{time:P('feedtime'),who:P('feedwho'),text:P('feedtext')}];
__live.view.campaign={name:P('campname'),notes:P('campnotes')};
__live.view.collections[0].name+=P('collname'); __live.view.collections[0].entries[0].t+=P('colltext'); __live.view.collections[0].entries[0].n+=P('colln');
window.alert=()=>{}; window.addEventListener('error',e=>{window.__errs=(window.__errs||'')+e.message+'; ';}); window.confirm=()=>true; window.prompt=()=>P('prompt');
const found=new Set(); let clicked=0, total=0;
let stage='';const write=()=>{let pre=document.getElementById('xss-report');if(!pre){pre=document.createElement('pre');pre.id='xss-report';pre.style.display='none';document.body.appendChild(pre);}pre.textContent=(window.__start||'')+' stage='+stage+' clicked='+total+' errs='+(window.__errs||'').slice(0,300)+'\n'+[...found].join('\n');};
const scan=(where)=>{stage=where.slice(0,80); for(const el of document.querySelectorAll('[data-xss]')) found.add('html '+el.dataset.xss+' @'+where); if(window.__xj){ found.add('js'+window.__xj+' @'+where); window.__xj=''; } write(); };
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
async function run(){
  await sleep(800); scan('load'); window.__start=(typeof sheet!=='undefined'&&sheet?sheet.character.name.slice(0,8):'-')+' party='+(typeof party!=='undefined'?party.length:'?')+' app='+document.getElementById('app').innerText.slice(0,150).replace(/\s+/g,' ');
  const tabsList=q.get('only')?[q.get('only')]:['actions','spells','inventory','features','background','notes','companions'];
  for(const t of tabsList){ try{ setTab(t);}catch(e){} await sleep(50); scan('tab '+t); stage='';
    clicked=0; const seen=new Set();
    for(let pass=0;pass<3;pass++){
      const els=[...document.querySelectorAll('#app [onclick], #app button, #app summary, #app [onchange]')];
      for(const el of els){ const key=el.getAttribute('onclick')||el.textContent; if(seen.has(key)) continue; seen.add(key);
        if(/report|Report|reload|location/.test(el.getAttribute('onclick')||'')) continue;
        try{ el.click(); if(el.onchange) el.dispatchEvent(new Event('change')); }catch(e){} clicked++; total++; await sleep(2); scan('click '+t+' '+(el.getAttribute('onclick')||el.textContent).slice(0,60));
        if(clicked>400) break; }
      try{ editing=null; lvl=null; mng=null; details=null; render(); }catch(e){} try{ setTab(t);}catch(e){} await sleep(20);
    }
  }
  stage='DONE'; write();
}
window.addEventListener('load',()=>run());
})();
