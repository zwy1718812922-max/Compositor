const {test}=require('node:test'),assert=require('node:assert/strict');
const {captureLayerStyle,restoreLayerStyle,comparableLayerStyle}=require('../src/app/layer-style-state.mjs'),{defaultEffect}=require('../src/effect-model.mjs');
test('browsing disabled effect defaults and edit flags do not change content',()=>{
 const layer={opacity:1,blend:'source-over'},original=captureLayerStyle(layer),initial=comparableLayerStyle(layer,original);
 layer.styles={stroke:defaultEffect('stroke'),gradientOverlay:defaultEffect('gradientOverlay')};layer.stylesModified=true;layer.fillOpacity=1;
 assert.deepEqual(comparableLayerStyle(layer,original),initial);restoreLayerStyle(layer,original);assert.deepEqual(layer,{opacity:1,blend:'source-over'});
});
test('disabled edited parameters and preexisting disabled effects remain content',()=>{
 const layer={opacity:1,blend:'source-over',stylesEnabled:false,styles:{stroke:defaultEffect('stroke')}},original=captureLayerStyle(layer),initial=comparableLayerStyle(layer,original);
 layer.styles.stroke.size=12;assert.notDeepEqual(comparableLayerStyle(layer,original),initial);restoreLayerStyle(layer,original);assert.equal(layer.styles.stroke.size,3);assert.equal(layer.stylesEnabled,false);
 layer.stylesEnabled=true;assert.notDeepEqual(comparableLayerStyle(layer,original),initial);restoreLayerStyle(layer,original);layer.styles={};assert.notDeepEqual(comparableLayerStyle(layer,original),initial);
});
test('restoring a style draft does not share mutable effect objects with its baseline',()=>{
 const layer={styles:{stroke:defaultEffect('stroke')},opacity:1,blend:'source-over'},original=captureLayerStyle(layer);layer.styles.stroke.enabled=true;
 restoreLayerStyle(layer,original);layer.styles.stroke.size=44;restoreLayerStyle(layer,original);assert.equal(layer.styles.stroke.size,3);assert.equal(layer.styles.stroke.enabled,false);
});
