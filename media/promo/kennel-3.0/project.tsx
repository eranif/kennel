/** @jsxImportSource @revideo/2d/lib */
import {makeProject} from '@revideo/core';
import scene from './scene';

export default makeProject({
  name: 'kennel-3.0-promo',
  experimentalFeatures: true,
  scenes: [scene],
  settings: {
    shared: {
      size: {x: 1920, y: 1080},
      background: '#000000',
    },
    rendering: {fps: 30},
    preview: {fps: 30},
  },
});
