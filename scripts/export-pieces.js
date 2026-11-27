// Offline export of the approved, authored vector sources. No downloaded code.
const fs=require('fs'),vm=require('vm');
const context=vm.createContext({});
vm.runInContext(fs.readFileSync('design/reference-v3/assets.js','utf8')+'\nglobalThis.LesteAssets=LesteAssets;',context);
vm.runInContext(fs.readFileSync('design/reference-v3/theme.js','utf8'),context);
for(const set of ['classic','geometric','minimal'])for(const piece of 'PNBRQKpnbrqk'){
 const body=context.LesteTheme.piece(piece,set);
 fs.writeFileSync(`data/pieces/${set}-${piece===piece.toUpperCase()?'w':'b'}${piece.toLowerCase()}.svg`,
   `<svg xmlns="http://www.w3.org/2000/svg" width="45" height="45" viewBox="0 0 45 45">${body}</svg>\n`);
}
