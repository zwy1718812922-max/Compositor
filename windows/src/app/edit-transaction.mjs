// Preview changes remain outside history. The commit adapter creates one command
// from the restored baseline; only the edited parameter values are copied here.
export function createEditTransaction({read,write,valid=()=>true}){
 const before=structuredClone(read());let active=true;
 function restore(){write(structuredClone(before));}
 return {
  get active(){return active;},
  preview(update){if(!active||!valid())return false;const next=structuredClone(read());update(next);write(next);return true;},
  cancel(){if(!active)return false;active=false;restore();return true;},
  commit(apply){
   if(!active)return false;
   const allowed=valid(),changed=JSON.stringify(read())!==JSON.stringify(before);
   active=false;restore();if(!allowed||!changed)return false;
   return apply()!==false;
  }
 };
}
