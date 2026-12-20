// Reproducible 1080p gameplay and motion checks. Run through the remote GPU pool.
import {mkdirSync} from 'node:fs';
import {resolve} from 'node:path';
import {openCart, gpusArg} from './lib/romdev.mjs';

const scenes = {
  snowball: [1430,'SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21'],
  elfbowl: [240,'ELFBOWL_SEATS=p,c1 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5'],
  sledrace: [1140,'SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=3'],
  train: [2080,'TRAIN_PLAYERS=2 TRAIN_LEVEL=1 TRAIN_SEED=4'],
  workshop: [1580,'WS_PLAY=2:c1,c2,c1,c0 WS_SEED=3'],
  ornaments: [1150,'ORN_PLAYERS=4 ORN_CPU=1 ORN_SEED=2'],
  carols: [2125,'CAROLS_SONG=0 CAROLS_CPU=2'],
  sleigh: [990,'SLEIGH_SEATS=c2,c1,c2,c1 SLEIGH_SEED=3 SLEIGH_STREET=0'],
  gingerbread: [2960,'GB_PLAYERS=4 GB_MODE=0 GB_SEED=3 GB_ROUND=1']
};
for (const gpu of gpusArg()) {
  const dest = resolve('out/gate/holiday',gpu);
  mkdirSync(dest,{recursive:true});
  for (const game of (process.env.GAMES || Object.keys(scenes).join(' ')).split(' ')) {
    const [start,env] = scenes[game];
    const h = await openCart(game === 'elfbowl' ? game : game+'_auto',
      {gpu,tag:'gallery-'+game,seed:1,load:{firstCommand:'env '+env}});
    try {
      for (const offset of [0,12,36]) {
        await h.step(start+offset-h.frame);
        await h.shot(resolve(dest,game+'-'+offset+'.png'));
      }
      console.log(game,gpu,h.frame);
    } finally { await h.close(); }
  }
}
