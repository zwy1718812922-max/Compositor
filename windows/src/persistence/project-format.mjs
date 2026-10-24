// Windows format only. macOS .comp has its own manifest and version policy.
export const PROJECT_FORMAT='com.compositor.windows';
export const CURRENT_PROJECT_VERSION=15;
export const MIN_PROJECT_VERSION=1;
export const MAX_DOCUMENT_SIDE=16384;
export const MAX_DOCUMENT_PIXELS=MAX_DOCUMENT_SIDE*MAX_DOCUMENT_SIDE;
export function supportsProjectVersion(version){return Number.isInteger(version)&&version>=MIN_PROJECT_VERSION&&version<=CURRENT_PROJECT_VERSION;}
