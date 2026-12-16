export const screens = [{ name: 'DefaultDisplay', width: 1280, height: 720 }, { name: 'mini', width: 800, height: 450 }];

export function table({ send, event, slide, clear, sound, variable, on }) {
   let inGame = false, score = 0, bonus = 0, spins = 0, ball = 1, video = false, ending = false;
   const add = (points, more = 0) => {
      variable('score', (score += points));
      if (more) variable('bonus', (bonus += more));
   };
   const playing = () => inGame && !ending;
   const endVideo = () => {
      if (video) clear('video');
      video = false;
   };
   const startBall = () => {
      ending = false;
      send(`ball_start?player_num=int:1&ball=int:${ball}`);
      clear('attract');
      variable('spins', spins);
      variable('bonus', (bonus = 0));
      slide('game', { mode: 'base', priority: 100 });
      slide('ball', { expire: 2.5, mode: 'base', priority: 100 });
      sound('start');
   };
   const spin = () => {
      if (!playing() || video) return;
      add(100, 25);
      spins += 1;
      sound('spinner');
      if (spins === 25) {
         add(5000);
         spins = 0;
         slide('jackpot', { expire: 3, mode: 'base', priority: 100 });
         sound('jackpot');
      }
      variable('spins', spins);
   };
   const nextBall = () => {
      clear('bonus');
      if (ball < 3) {
         ball += 1;
         variable('ball', ball);
         return startBall();
      }
      inGame = ending = false;
      slide('attract', { mode: 'attract', priority: 120 });
      sound('music', 'stop');
   };
   on('video_jumped', () => add(500));
   on('video_done', endVideo);
   slide('attract', { mode: 'attract', priority: 120 });

   return {
      Start() {
         if (inGame) return;
         inGame = true;
         ball = 1;
         spins = 0;
         send('player_added?player_num=int:1');
         variable('score', (score = 0));
         startBall();
         sound('music');
      },
      Spinner: spin,
      'Spinner x10'() {
         for (let i = 0; i < 10; i++) setTimeout(spin, i * 60);
      },
      Bumper() {
         if (playing()) add(50, 50);
      },
      Sling() {
         if (playing()) add(10, 10);
      },
      Saucer() {
         if (!playing() || video) return;
         add(1000, 500);
         video = true;
         slide('video', { mode: 'video', priority: 110 });
      },
      Flipper() {
         if (video) event('video_jump');
      },
      Drain() {
         if (!playing()) return;
         ending = true;
         endVideo();
         clear('base');
         slide('bonus', { mode: 'bonus', priority: 150 });
         sound('bonus');
         add(bonus);
         setTimeout(nextBall, 4000);
      },
   };
}
