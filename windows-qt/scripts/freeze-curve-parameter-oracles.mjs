import fs from 'node:fs';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {curveSegments} from 'file:///E:/Compositor/windows/src/curve-model.mjs';
const output=fileURLToPath(new URL('../tests/fixtures/curve-parameter-oracles.json',import.meta.url));
if(fs.existsSync(output))throw Error('Curve parameter reference already frozen');
const cases=JSON.parse(fs.readFileSync(fileURLToPath(new URL('../tests/fixtures/curve-frame-oracles.json',import.meta.url)))).cases.map(({input})=>{const segments=curveSegments(input);return{input,spans:segments.map(s=>[s.parameterStart,s.parameterEnd]),parameters:segments.parameters||[]};});
const source='E:/Compositor/windows/src/curve-model.mjs';fs.writeFileSync(output,JSON.stringify({source:{path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex')},cases}));console.log(JSON.stringify({cases:cases.length}));
