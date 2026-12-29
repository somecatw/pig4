'use strict';
try {
  importScripts('./probe.js');
  self.onmessage = ({data}) => {
    try {
      const before = increment(data.module, data.memory);
      self.postMessage({before});
    } catch (error) {
      self.postMessage({error: String(error)});
    }
  };
  self.postMessage({ready: true});
} catch (error) {
  self.postMessage({error: 'importScripts · ' + error});
}
