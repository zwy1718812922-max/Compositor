// Local verification data only; the ICC profile itself is not redistributed.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {initColorProfile,releaseColorProfile} from 'file:///E:/Compositor/windows/src/color-engine.mjs';
const output=fileURLToPath(new URL('../tests/fixtures/color-oracle.json',import.meta.url));
if(fs.existsSync(output))throw Error('Color oracle already exists; refuse overwrite.');
const profilePath='E:/Compositor/windows/validation/architecture-upgrade/p6-20261024/regression/reference.icm';
const icc=fs.readFileSync(profilePath),owner={};const profile=await initColorProfile(icc.toString('base64'),owner);
const input=[];for(const r of [0,32,64,96,128,160,192,224,255])for(const g of [0,32,64,96,128,160,192,224,255])for(const b of [0,32,64,96,128,160,192,224,255])input.push(r,g,b);
const rgb=Uint8Array.from(input),cmyk=profile.toCmyk(rgb),proof=profile.toRgb(cmyk);
fs.writeFileSync(output,JSON.stringify({profilePath,profileSha256:crypto.createHash('sha256').update(icc).digest('hex'),source:'Original lcms-wasm 1.0.5, relative-colorimetric + black-point compensation',name:profile.name,inputRgb:Buffer.from(rgb).toString('base64'),expectedCmyk:Buffer.from(cmyk).toString('base64'),expectedProofRgb:Buffer.from(proof).toString('base64'),maxCmykDifference:1,maxRgbDifference:1,samples:rgb.length/3}));releaseColorProfile(owner);console.log(JSON.stringify({samples:rgb.length/3}));
