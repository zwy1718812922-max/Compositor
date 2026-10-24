const {test}=require('node:test'),assert=require('node:assert/strict');
const {renderColorPolicy,proofStatus}=require('../src/render-color-policy.mjs');
test('color policy describes RGB proxy storage and encoded blending without exposing profile data',()=>{
 const p={colorMode:'CMYK',colorProfile:{data:'private profile bytes'}},policy=renderColorPolicy(p);
 assert.equal(policy.storage,'rgba8-srgb');assert.equal(policy.blendSpace,'srgb-encoded');assert.equal(policy.iccTransform,'srgb-cmyk-srgb');assert.equal(policy.iccStage,'after-composite');assert.equal(policy.renderingIntent,'relative-colorimetric');assert.equal(policy.blackPointCompensation,true);assert.equal(policy.alpha,'canvas-premultiplied');assert.equal(policy.pixelAlpha,'unassociated');assert(Object.isFrozen(policy));assert(!JSON.stringify(policy).includes(p.colorProfile.data));assert.deepEqual(structuredClone(policy),policy);
});
test('proof status distinguishes disabled, missing and uninitialized ICC from an applied transform',()=>{
 const p={colorMode:'CMYK',colorProfile:{data:'profile'}};
 assert.equal(proofStatus(renderColorPolicy({}),false),'not-applicable');assert.equal(proofStatus(renderColorPolicy({colorMode:'CMYK'}),false),'profile-missing');assert.equal(proofStatus(renderColorPolicy(p),false),'profile-not-ready');assert.equal(proofStatus(renderColorPolicy(p),true),'applied');
 const raw=renderColorPolicy(p,{proof:false});assert.equal(raw.iccProof,false);assert.equal(raw.iccTransform,'none');assert.equal(raw.iccStage,'none');assert.equal(proofStatus(raw,true),'disabled');
});
