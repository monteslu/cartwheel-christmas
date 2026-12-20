// Drag from the visible ball near the bottom edge in the human aim view.
import assert from 'node:assert/strict';
import {call, openCart, gpusArg} from './lib/romdev.mjs';

for (const gpu of gpusArg()) {
  for (const id of [1,0]) {
    const h=await openCart('elfbowl',{gpu,tag:'pins-drag-'+id,seed:1,
      load:{firstCommand:'env ELFBOWL_SEATS=p ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5 ELFBOWL_HELPER=0'}});
    try {
      await h.step(255);
      const pointer=async(y,down=true)=>{
        await call('input',{op:'pointer',x:960,y,id,left:down,active:down},h.session);
        await h.step(3);
      };
      assert.equal(+await h.read('game.state'),3);
      await pointer(866);
      await pointer(869);
      await pointer(869,false);
      assert.equal(+await h.read('game.throws'),0,'a tiny tap must not throw');
      await pointer(866);
      await pointer(1067);
      assert.equal(+await h.read("shot.fill_x100"),100,"full power must fit on screen");
      await pointer(1028);
      const fill=+await h.read('shot.fill_x100');
      await pointer(1028,false);
      const power=+await h.read('shot.power_x100');
      const throws=+await h.read('game.touch_throws');
      console.log({gpu,id,fill,power,throws});
      assert.equal(throws,1);
      assert.equal(power,fill);
      assert.equal(+await h.read('shot.sweet'),1,'gold band must be reachable from the ball with room to release');
    } finally { await h.close(); }
  }
}
