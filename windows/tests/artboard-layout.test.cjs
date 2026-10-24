const {test}=require('node:test'),assert=require('node:assert/strict');
const {captureArtboardLayout}=require('../src/app/artboard-layout.mjs'),{createDeferredTransaction}=require('../src/app/deferred-transaction.mjs');
test('rollback restores global geometry, layer order, guides and resource references after normalization',()=>{
 const pixels={},mask={x:5,y:7,canvas:pixels},board={id:'a',x:0,y:0,artboard:{width:100,height:90}},child={id:'b',x:10,y:20,canvas:pixels,mask},guide={axis:'x',position:40},ruler={origin:{x:2,y:3}},p={width:100,height:90,layers:[board,child],activeId:'a',guides:[guide],ruler};
 const restore=captureArtboardLayout(p),history={undoStack:[],redoStack:['future'],push(s){this.undoStack.push(s);this.redoStack=[];},trim(){}},tx=createDeferredTransaction({before:'saved',history,read:()=>p.width,restore});p.width=120;
 assert.throws(()=>tx.finish(false,()=>{board.x=50;board.artboard.width=120;child.x+=50;child.mask.x+=50;guide.position+=50;p.ruler={origin:{x:52,y:3}};p.height=110;p.layers.reverse();p.layers.push({id:'copy'});p.activeId='copy';throw new Error('canvas resize failed');}),/canvas resize failed/);
 assert.equal(p.width,100);assert.equal(p.height,90);assert.deepEqual(p.layers,[board,child]);assert.equal(p.activeId,'a');assert.equal(child.x,10);assert.equal(board.artboard.width,100);assert.equal(mask.x,5);assert.equal(guide.position,40);assert.equal(p.ruler,ruler);assert.equal(child.canvas,pixels);assert.equal(mask.canvas,pixels);assert.deepEqual(history.redoStack,['future']);assert.equal(history.undoStack.length,0);
});
