const fs=require('node:fs'),path=require('node:path');
const {PROJECT_FORMAT,CURRENT_PROJECT_VERSION,MIN_PROJECT_VERSION}=require('../src/persistence/project-format.mjs');
function nativeFormatSource(){return '// Generated from src/persistence/project-format.mjs.\ninternal static class ProjectFormat {\n    internal const string Id = '+JSON.stringify(PROJECT_FORMAT)+';\n    internal const int CurrentVersion = '+CURRENT_PROJECT_VERSION+';\n    internal const int MinVersion = '+MIN_PROJECT_VERSION+';\n}\n';}
if(require.main===module){const output=process.argv[2];if(!output)throw new Error('Output path required');fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,nativeFormatSource());}
module.exports={nativeFormatSource};
