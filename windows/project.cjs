const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {validateProject,pngPixels,MAX_BYTES}=require('./src/persistence/project-schema.mjs');
async function readProject(file) {
  const project=validateProject(JSON.parse(await fs.readFile(file,'utf8')));if(project.layers.some(layer=>layer.asset||layer.mask?.asset))throw Error('二进制资产需要完整的.ccompx项目容器。');return project;
}
async function atomicWrite(file, data) {
  const temp = path.join(path.dirname(file), `.${path.basename(file)}.${crypto.randomUUID()}.tmp`);
  try {
    await fs.writeFile(temp, data, { flag: 'wx' });
    await fs.rename(temp, file);
  } finally { await fs.rm(temp, { force: true }).catch(() => {}); }
}
async function saveProject(file, project) {
  validateProject(project);
  const data = JSON.stringify(project);
  await atomicWrite(file, data);
}
module.exports = { validateProject, readProject, saveProject, atomicWrite, pngPixels, MAX_BYTES };
