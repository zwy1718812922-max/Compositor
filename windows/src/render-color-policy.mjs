// Preserve the existing RGBA8, encoded-sRGB compositing and post-composite proof.
// A CMYK document still stores editable RGB proxies; it does not blend CMYK ink.
export function renderColorPolicy(project,{proof=true}={}){
 const mode=project.colorMode||'RGB',iccProof=proof&&mode==='CMYK';
 return Object.freeze({workingSpace:project.colorSpace||'sRGB',mode,proof,alpha:'canvas-premultiplied',pixelAlpha:'unassociated',storage:'rgba8-srgb',blendSpace:'srgb-encoded',iccProof,
  profile:project.colorProfile?.data?'embedded':'missing',iccTransform:iccProof?'srgb-cmyk-srgb':'none',iccStage:iccProof?'after-composite':'none',renderingIntent:'relative-colorimetric',blackPointCompensation:true});
}
export function proofStatus(policy,profileReady){
 if(!policy.iccProof)return policy.mode==='CMYK'?'disabled':'not-applicable';
 return policy.profile==='missing'?'profile-missing':profileReady?'applied':'profile-not-ready';
}
