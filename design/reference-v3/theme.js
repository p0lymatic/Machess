/* Authored motion; independent of proprietary implementations. */
const LesteTheme=(()=>{
 function motion(t,mode='expressive'){
  t=Math.max(0,Math.min(1,t));
  const p=1-Math.pow(1-t,4),wave=t===0||t===1?0:Math.sin(Math.PI*t);
  return {p,lift:mode==='expressive'?5*wave:1.6*wave,scale:1+(mode==='expressive'?.055:.018)*wave,shadow:wave};
 }
 const defaults={accent:'#a7c881',light:'#d6d6bd',dark:'#7c8765',mark:'#ddd785',pieces:'classic',board:'flat',mode:'expressive',duration:320};
 function validate(input){const v=input&&typeof input==='object'?input:{};const o={...defaults};for(const k of ['accent','light','dark','mark'])if(typeof v[k]==='string'&&/^#[0-9a-f]{6}$/i.test(v[k]))o[k]=v[k].toLowerCase();for(const [k,list] of Object.entries({pieces:['classic','geometric','minimal'],board:['flat','wood','tournament'],mode:['off','soft','expressive']}))if(list.includes(v[k]))o[k]=v[k];if([240,300,320,360].includes(v.duration))o.duration=v.duration;return o;}
 const shapes={
 geometric:{P:'<circle cx="22.5" cy="12" r="5.5"/><path d="M19 20h7l4 16H15z"/>',R:'<path d="M10 7h6v6h4V7h5v6h4V7h6v13l-5 3 1 13H14l1-13-5-3z"/>',N:'<path d="M12 36l4-13-6-2 9-13 10 3 5 12-3 13z"/><path d="M19 8l-1-5 8 6"/><path d="M18 18h3" fill="none"/>',B:'<path d="M22.5 5l9 12-7 9 7 10H14l7-10-7-9z"/><path d="M25 12l-5 8" fill="none"/>',Q:'<path d="M11 12l7 7 4.5-12L27 19l7-7-4 24H15z"/><circle cx="11" cy="9" r="2.5"/><circle cx="22.5" cy="5" r="2.5"/><circle cx="34" cy="9" r="2.5"/>',K:'<path d="M12 17h21l-5 19H17z"/><path d="M22.5 4v13M17 9h11" fill="none" stroke-width="3.5"/>'},
 minimal:{P:'<circle cx="22.5" cy="13" r="6"/><path d="M20 22h5v10l6 5H14l6-5z"/>',R:'<path d="M12 9h5v5h4V9h4v5h4V9h4v11H12zM17 20h11v14H17z"/>',N:'<path d="M13 37c0-9 3-14 10-18l-10 3-3-4L22 7c11 1 13 12 10 20l-4 10z"/><path d="M23 7l4-4 2 7"/><circle cx="23" cy="13" r="1.3" fill="currentColor"/>',B:'<ellipse cx="22.5" cy="15" rx="7" ry="10"/><path d="M20 25h5l5 12H15zM25 7l-5 9"/>',Q:'<path d="M11 11l4 13h15l4-13-8 7-3.5-12L19 18zM17 26h11l3 11H14z"/><circle cx="11" cy="8" r="2"/><circle cx="34" cy="8" r="2"/>',K:'<path d="M13 21c0-7 19-7 19 0l-5 16H18z"/><path d="M22.5 3v14M17 8h11" fill="none" stroke-width="3"/>'}
 };
 function piece(p,set='classic'){if(set==='classic')return LesteAssets.pieces[p]||'';const white=p===p.toUpperCase(), fill=white?'#f9f6e9':'#282725',stroke=white?'#292725':'#ece5d4';return `<g fill="${fill}" color="${stroke}" stroke="${stroke}" stroke-width="1.7" stroke-linejoin="round" stroke-linecap="round">${shapes[set][p.toUpperCase()]}<path d="M12 38h21v3H12z"/></g>`;}
 return {motion,defaults,validate,piece};
})();
globalThis.LesteTheme=LesteTheme;
