// Populate the mount before Qt reads settings, endings or timeline slots.
if (!ENVIRONMENT_IS_PTHREAD) {
    Module['preRun'] = Module['preRun'] || [];
    Module['preRun'].push(function () {
        const path = '/saves';
        const warn = function (error) {
            console.error('Save storage unavailable', error);
            const warning = document.getElementById('warning');
            if (warning) warning.textContent = '无法访问浏览器存档，本次进度可能无法保存。';
        };
        // Emscripten 3.1.56 has no IDBFS autoPersist. Watch just this mount,
        // including QSaveFile's atomic rename and recursive slot deletion.
        // Never push an empty tree back if the initial read failed.
        let ready = false, dirty = false, busy = false;
        function flush() {
            if (!ready || busy || !dirty) return;
            dirty = false;
            busy = true;
            FS.syncfs(false, function (error) {
                busy = false;
                if (error) {
                    dirty = true;
                    warn(error);
                    return;
                }
                flush();
            });
        }
        function changed() {
            if (!ready) return;
            dirty = true;
            if (!busy) queueMicrotask(flush);
        }
        function watch(node) {
            // MEMFS shares operation tables across files. Only wrap our copies.
            if (FS.isDir(node.mode)) {
                const ops = node.node_ops;
                node.node_ops = Object.assign({}, ops);
                for (const key of ['mknod', 'rename', 'unlink', 'rmdir']) {
                    node.node_ops[key] = function (...args) {
                        const result = ops[key](...args);
                        if (key === 'mknod') watch(result);
                        changed();
                        return result;
                    };
                }
            } else if (FS.isFile(node.mode)) {
                const ops = node.stream_ops;
                node.stream_ops = Object.assign({}, ops, {
                    write(...args) {
                        const count = ops.write(...args);
                        changed();
                        return count;
                    }
                });
            }
        }
        FS.mkdir(path);
        addRunDependency('load-saves');
        try {
            watch(FS.mount(IDBFS, {}, path));
            FS.syncfs(true, function (error) {
                ready = !error;
                if (error) warn(error);
                removeRunDependency('load-saves');
            });
        } catch (error) {
            warn(error);
            removeRunDependency('load-saves');
        }
    });
}
