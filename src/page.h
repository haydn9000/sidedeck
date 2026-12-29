#pragma once
// The page a phone or computer sees. Plain text from the device is only ever set with textContent or value.
static const char PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Sidedeck</title>
<style>
:root{color-scheme:dark;--bg:#0b0e1e;--p:#171c36;--t:#e9edf6;--d:#9aa6c8;--y:#ffd34d;--c:#4fe3e8;--m:#ff5fb0}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--t);font:17px/1.45 system-ui,sans-serif;padding:20px 16px 110px;max-width:560px;margin:auto}
h1{font:800 26px ui-monospace,Consolas,monospace;color:var(--y);margin:0 0 4px}h2{font-size:18px;margin:0 0 12px}
section{background:var(--p);padding:16px;margin:16px 0;border-left:4px solid var(--c)}
label{display:block;color:var(--d);font-size:15px;margin:10px 0 4px}
input,select,button{font:inherit;color:var(--t);background:#0f1329;border:1px solid #4a558a;padding:11px;width:100%;min-height:46px;border-radius:0}
input[type=checkbox]{width:24px;min-height:24px;height:24px;flex:none;accent-color:var(--m)}
button{background:var(--c);color:#08101c;font-weight:700;border:0;cursor:pointer}button.x{background:#0f1329;color:var(--t);border:1px solid #4a558a;width:46px;flex:none}
button.alt{background:#2a3260;color:var(--t)}:focus-visible{outline:3px solid var(--y);outline-offset:2px}
.r{display:flex;gap:8px;align-items:center;margin:8px 0}.d{color:var(--d);font-size:15px;margin:6px 0}
#bar{position:fixed;left:0;right:0;bottom:0;background:#0b0e1eee;padding:12px 16px}#bar>div{max-width:528px;margin:auto}
#msg{min-height:22px;color:var(--y);font-size:15px;margin-bottom:6px}[hidden]{display:none!important}
</style></head><body>
<h1>SIDEDECK</h1><p class="d" id="st">Connecting...</p>
<section id="login" hidden><h2>Type the code on the screen</h2><form id="lf"><label for="code">Code</label><input id="code" inputmode="numeric" autocomplete="off" maxlength="8"><p></p><button>Open</button></form></section>
<div id="main" hidden>
<section><h2>To-do board</h2><div id="board"></div><form class="r" id="af"><input id="add" maxlength="80" placeholder="Something to do" aria-label="New to-do"><button class="x" aria-label="Add">+</button></form></section>
<section><h2>Wi-Fi</h2><p class="d" id="ws"></p><label for="ssid">Network (2.4 GHz)</label><input id="ssid" list="nets" maxlength="32" autocapitalize="none" autocorrect="off"><datalist id="nets"></datalist><div id="nl"></div>
<label for="pass">Password</label><input id="pass" type="password" maxlength="63" autocomplete="off"><p></p><button id="join" type="button">Join this network</button></section>
<section><h2>Place</h2><label for="city">Town or city, for the weather and clock</label><div class="r"><input id="city" maxlength="60"><button class="x" style="width:auto" id="find" type="button">Find</button></div><div id="found"></div>
<label for="metric">Units</label><select id="metric"><option value="1">Celsius, km/h</option><option value="0">Fahrenheit, mph</option></select></section>
<section><h2>Alarm</h2><div class="r"><input type="checkbox" id="aon"><label for="aon" style="margin:0">On, every day at</label><input type="time" id="aat" style="width:auto" aria-label="Alarm time"></div></section>
<section><h2>Radio stations</h2><p class="d">Direct MP3 and AAC stream addresses work, not web pages.</p><div id="radio"></div><button type="button" class="alt" id="ar">Add a station</button></section>
<section><h2>Home Assistant</h2><p class="d">Turn your lights on and off from the Lights app. In Home Assistant, open your profile, then Security, and create a long-lived access token. A user of its own that is not an administrator is safest.</p>
<label for="hu">Address (this is the usual one; if it does not answer, use its number, like 192.168.1.5:8123)</label><input id="hu" maxlength="120" inputmode="url" autocapitalize="none" autocorrect="off" placeholder="homeassistant.local:8123"><label for="hk">Access token</label><input id="hk" type="password" maxlength="600" autocomplete="off"><p class="d" id="hs" role="status"></p><button id="hb" type="button">Connect</button><button id="hf" type="button" class="alt" style="margin-top:6px">Forget it</button></section>
</div>
<div id="bar" hidden><div><div id="msg" role="status"></div><button id="save">Save</button></div></div>
<script>
const $=i=>document.getElementById(i),E=(t,p={})=>Object.assign(document.createElement(t),p);let S,place=null;const HA='homeassistant.local:8123';
const api=async(p,b)=>{const r=await fetch(p,b?{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b)}:{});if(r.status==401){ask();throw Error('Type the code first')}if(!r.ok)throw Error(await r.text()||'Something went wrong');return r.json()};
const say=t=>$('msg').textContent=t;
function ask(){$('login').hidden=false;$('main').hidden=$('bar').hidden=true;$('st').textContent='This keeps other people on your network out.';$('code').focus()}
function board(){$('board').replaceChildren(...S.board.map((b,i)=>{const r=E('div',{className:'r'}),c=E('input',{type:'checkbox',checked:b.d,ariaLabel:'Done'}),t=E('input',{value:b.t,maxLength:80,ariaLabel:'To-do'}),x=E('button',{type:'button',className:'x',textContent:'\u00d7',ariaLabel:'Remove'});c.onchange=()=>b.d=c.checked;t.oninput=()=>b.t=t.value;x.onclick=()=>{S.board.splice(i,1);board()};r.append(c,t,x);return r}))}
function radio(){$('radio').replaceChildren(...S.radio.map((b,i)=>{const w=E('div'),r=E('div',{className:'r'}),n=E('input',{value:b.n,maxLength:40,placeholder:'Name',ariaLabel:'Station name'}),x=E('button',{type:'button',className:'x',textContent:'\u00d7',ariaLabel:'Remove'}),u=E('input',{value:b.u,maxLength:200,placeholder:'http://...',inputMode:'url',ariaLabel:'Stream address'});n.oninput=()=>b.n=n.value;u.oninput=()=>b.u=u.value;x.onclick=()=>{S.radio.splice(i,1);radio()};r.append(n,x);w.append(r,u);return w}))}
function wifi(){$('ws').textContent=S.wifi?'Connected to '+S.ssid+'.':S.ssid?'Looking for '+S.ssid+'.':'Not connected yet.';$('nets').replaceChildren(...S.nets.map(n=>E('option',{value:n})));$('nl').replaceChildren(...S.nets.slice(0,6).map(n=>{const b=E('button',{type:'button',className:'alt',textContent:n,style:'margin-top:6px'});b.onclick=()=>{$('ssid').value=n;$('pass').focus()};return b}))}
async function load(){try{S=await api('/api/state')}catch(e){return}
$('login').hidden=true;$('main').hidden=$('bar').hidden=false;$('st').textContent='Changes show up on the device when you save.';
$('city').value=S.city;$('metric').value=S.metric?1:0;$('aon').checked=S.alarm;$('aat').value=[S.at/60|0,S.at%60].map(v=>String(v).padStart(2,'0')).join(':');$('ssid').value=S.ssid;$('hu').value=S.home||HA;$('hs').textContent=S.homeSay;$('hk').placeholder=S.home?'Saved, hidden':'';board();radio();wifi()}
function plus(){const v=$('add').value.trim();if(v){S.board.push({t:v,d:false});$('add').value='';board()}}
async function save(){plus();const[h,m]=$('aat').value.split(':').map(Number);const b={city:$('city').value.trim(),metric:$('metric').value=='1',alarm:$('aon').checked,at:h*60+m||0,board:S.board.filter(b=>b.t.trim()),radio:S.radio.filter(r=>r.u.trim())};if(place&&place.name==b.city)Object.assign(b,{lat:place.lat,lon:place.lon});
$('save').disabled=true;try{await api('/api/save',b);say('Saved.')}catch(e){say(e.message)}$('save').disabled=false}
$('lf').onsubmit=async e=>{e.preventDefault();try{await api('/api/login',{code:$('code').value.trim()});load()}catch(x){$('st').textContent=x.message}};
$('af').onsubmit=e=>{e.preventDefault();plus();save()};$('ar').onclick=()=>{S.radio.push({n:'',s:'',u:''});radio()};$('save').onclick=save;
$('find').onclick=async()=>{const q=$('city').value.trim();if(!q)return;say('Searching...');try{const l=await api('/api/cities',{q});say(l.length?'':'No match. Check the spelling.');$('found').replaceChildren(...l.map(c=>{const b=E('button',{type:'button',className:'alt',style:'margin-top:6px',textContent:c.name+(c.where?', '+c.where:'')});b.onclick=()=>{place=c;$('city').value=c.name;$('found').replaceChildren();say('Now press Save.')};return b}))}catch(e){say(e.message)}};
async function home(url,key){const h=$('hs');h.textContent=url?'Connecting...':'';try{await api('/api/home',{url,key});$('hk').value='';$('hk').placeholder=url?'Saved, hidden':'';if(!url){$('hu').value=HA;h.textContent='Forgotten.';return}
for(let i=0;i<20;i++){await new Promise(r=>setTimeout(r,1500));const s=await api('/api/state');if(s.homeSay){$('hu').value=s.home;h.textContent=s.homeSay;return}}h.textContent='No answer yet. Look at the Lights app on the device.'}catch(e){h.textContent=e.message}}
$('hb').onclick=()=>$('hu').value.trim()?home($('hu').value.trim(),$('hk').value.trim()):$('hu').focus();$('hf').onclick=()=>home('','');
$('join').onclick=async()=>{if(!$('ssid').value)return say('Choose a network first.');say('Joining '+$('ssid').value+'...');await save();try{await api('/api/wifi',{ssid:$('ssid').value,pass:$('pass').value})}catch(e){return say(e.message)}
say('Joining '+$('ssid').value+'...');for(let i=0;i<25;i++){await new Promise(r=>setTimeout(r,1500));try{const s=await api('/api/state');S.wifi=s.wifi;S.ssid=s.ssid;if(s.wifi){$('pass').value='';wifi();return say('Connected. You can close this page.')}if(s.failed)return say('Could not join. Check the password.')}catch(e){}}say('Lost touch. Look at the device: it shows if it worked.')};
(async()=>{try{await fetch('/api/time',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({now:Math.floor(Date.now()/1000),off:-new Date().getTimezoneOffset()*60})})}catch(e){}load()})();
</script></body></html>)HTML";
