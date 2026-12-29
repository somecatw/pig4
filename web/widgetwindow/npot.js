// Qt before 6.10.1 tests GLES extension names even for core ES 3 features.
// Local to this Emscripten module. Leave the browser's WebGL API untouched.
if (typeof window !== 'undefined' &&
    new URLSearchParams(window.location.search).get('gl') !== 'raw' &&
    typeof webglGetExtensions === 'function') {
    const originalExtensions = webglGetExtensions;
    webglGetExtensions = function () {
        const names = originalExtensions();
        if (GL.currentContext.version >= 2 && !names.includes('GL_OES_texture_npot'))
            return names.concat(['GL_OES_texture_npot']);
        return names;
    };
}
