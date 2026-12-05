// Overflow check for the player page preview (tools/player_page_preview). Reports, in a hidden
// <pre id="overflow-report">: the page scrolling sideways, boxes cutting their content without an ellipsis, and
// elements sticking out of their parent. Scrolling containers (wide tables on phones) are skipped.
(function(){
const q=new URLSearchParams(location.search);
try{ if(q.get('shown')) localStorage.setItem('shown',q.get('shown')); if(q.get('tab')) localStorage.setItem('tab',q.get('tab')); }catch(e){}
function desc(el){ let s=el.tagName.toLowerCase()+(el.className&&typeof el.className==='string'?'.'+el.className.trim().split(/\s+/).join('.'):''); const t=(el.innerText||'').trim().replace(/\s+/g,' ').slice(0,50); return s+' "'+t+'"'; }
function report(){
  const out=[]; const W=document.documentElement.clientWidth;
  if (document.documentElement.scrollWidth>W+1) out.push('page scrolls sideways: '+document.documentElement.scrollWidth+' > '+W);
  const done=new Set();
  for (const el of document.querySelectorAll('#app *')) {
    let skip=false; for(let a=el.parentElement;a;a=a.parentElement){ if(done.has(a)){skip=true;break;} const ac=getComputedStyle(a); if(/auto|scroll/.test(ac.overflowX)){skip=true;break;} }
    if (skip) continue;
    const cs=getComputedStyle(el); if (cs.display==='none'||cs.visibility==='hidden') continue;
    const r=el.getBoundingClientRect(); if(!r.width||!r.height) continue;
    if (cs.position==='fixed'||cs.position==='absolute') continue;
    if (el.scrollWidth>el.clientWidth+1 && /hidden|clip/.test(cs.overflowX) && cs.textOverflow!=='ellipsis' && el.clientWidth>0) { out.push('cut: '+desc(el)); done.add(el); continue; }
    const p=el.parentElement; if(!p) continue; const pr=p.getBoundingClientRect(); const pcs=getComputedStyle(p);
    const right=pr.right-parseFloat(pcs.borderRightWidth||0)+1, left=pr.left+parseFloat(pcs.borderLeftWidth||0)-1;
    if (r.right>right+1||r.left<left-1) { out.push('sticks out '+Math.round(Math.max(r.right-right,left-r.left))+'px: '+desc(el)+' in '+desc(p)); done.add(el); }
  }
  const pre=document.createElement('pre'); pre.id='overflow-report'; pre.textContent=out.length?out.join('\n'):'OK'; pre.style.display='none'; document.body.appendChild(pre);
}
// ?open=<collection id>: the Collections tab with that collection and its second entry open.
window.addEventListener('load',()=>{ if(q.get('open')) setTimeout(()=>{ openCollection=q.get('open'); openEntry=q.get('open')+'|1'; render(); },500); setTimeout(report,1500); });
})();
