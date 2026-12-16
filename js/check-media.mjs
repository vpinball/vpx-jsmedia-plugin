import { execFileSync } from 'node:child_process';
import { readdirSync, statSync } from 'node:fs';
import path from 'node:path';

const root = path.resolve(process.argv[2] ?? 'example/media-controller');
const files = (dir) => readdirSync(dir).flatMap((name) => {
   const file = path.join(dir, name);
   return statSync(file).isDirectory() ? files(file) : [file];
});
const probe = (file) => JSON.parse(execFileSync('ffprobe', ['-v', 'error', '-show_streams', '-show_format', '-of', 'json', file], { encoding: 'utf8' }));

let problems = 0;
for (const file of files(root)) {
   const ext = path.extname(file).toLowerCase();
   if (!['.mp4', '.m4a', '.wav', '.mp3', '.ogg', '.webm', '.mov', '.flac', '.mkv'].includes(ext)) continue;
   const { streams, format } = probe(file);
   const video = streams.find((s) => s.codec_type === 'video');
   const audio = streams.find((s) => s.codec_type === 'audio');
   const notes = [];
   if (!['.mp4', '.m4a', '.wav'].includes(ext)) notes.push(`${ext} is outside the set that plays everywhere: use .mp4, .m4a or .wav`);
   if (video) {
      if (video.codec_name !== 'h264') notes.push(`video is ${video.codec_name}, use H.264`);
      if (video.pix_fmt !== 'yuv420p') notes.push(`pixel format is ${video.pix_fmt}, use yuv420p`);
      if (video.height > 720) notes.push(`${video.width}x${video.height} is heavy on a phone, use 1280x720 or less`);
      const [frames, per = 1] = video.r_frame_rate.split('/').map(Number);
      if (frames / per > 30) notes.push(`${Math.round(frames / per)} fps, use 30`);
   }
   if (audio && ext !== '.wav' && audio.codec_name !== 'aac') notes.push(`audio is ${audio.codec_name}, use AAC`);
   if (audio && ext === '.wav' && !audio.codec_name.startsWith('pcm_s16')) notes.push(`audio is ${audio.codec_name}, use 16-bit PCM`);
   if (!video && Number(format.duration) > 60) notes.push(`${Math.round(format.duration)} s of audio: load it with stream: true`);
   console.log(`${notes.length ? 'CHECK' : 'ok   '}  ${path.relative(root, file)}`);
   for (const note of notes) console.log('         ' + note);
   problems += notes.length;
}
process.exit(problems ? 1 : 0);
