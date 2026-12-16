import { Filter, GpuProgram } from 'pixi.js';

const vertex = `
struct GlobalFilterUniforms {
  uInputSize: vec4<f32>,
  uInputPixel: vec4<f32>,
  uInputClamp: vec4<f32>,
  uOutputFrame: vec4<f32>,
  uGlobalFrame: vec4<f32>,
  uOutputTexture: vec4<f32>,
};

@group(0) @binding(0) var<uniform> gfu: GlobalFilterUniforms;

struct VSOutput {
  @builtin(position) position: vec4<f32>,
  @location(0) uv: vec2<f32>,
};

@vertex
fn mainVertex(@location(0) aPosition: vec2<f32>) -> VSOutput {
  var position = aPosition * gfu.uOutputFrame.zw + gfu.uOutputFrame.xy;
  position.x = position.x * (2.0 / gfu.uOutputTexture.x) - 1.0;
  position.y = position.y * (2.0 * gfu.uOutputTexture.z / gfu.uOutputTexture.y) - gfu.uOutputTexture.z;
  return VSOutput(vec4(position, 0.0, 1.0), aPosition * (gfu.uOutputFrame.zw * gfu.uInputSize.zw));
}
`;

const fragment = `
struct PlasmaUniforms {
  uTime: f32,
  uIntensity: f32,
  uColorA: vec3<f32>,
  uColorB: vec3<f32>,
};

@group(0) @binding(1) var uTexture: texture_2d<f32>;
@group(0) @binding(2) var uSampler: sampler;
@group(1) @binding(0) var<uniform> plasma: PlasmaUniforms;

@fragment
fn mainFragment(@location(0) uv: vec2<f32>) -> @location(0) vec4<f32> {
  let t = plasma.uTime;
  let p = uv * 6.0;
  let v = sin(p.x + t) + sin(p.y * 1.3 - t * 1.7) + sin((p.x + p.y) * 0.7 + t * 0.9) + sin(length(p - vec2(3.0)) * 1.5 - t * 2.0);
  let k = 0.5 + 0.5 * sin(v * 1.2);
  let color = mix(plasma.uColorA, plasma.uColorB, k) * plasma.uIntensity;
  let scene = textureSample(uTexture, uSampler, uv);
  return vec4(color * (1.0 - scene.a) + scene.rgb, 1.0);
}
`;

const rgb = (hex) => new Float32Array([((hex >> 16) & 255) / 255, ((hex >> 8) & 255) / 255, (hex & 255) / 255]);

export class PlasmaFilter extends Filter {
   constructor({ colorA = 0x101040, colorB = 0x6020a0, intensity = 1 } = {}) {
      super({
         gpuProgram: GpuProgram.from({ vertex: { source: vertex, entryPoint: 'mainVertex' }, fragment: { source: fragment, entryPoint: 'mainFragment' } }),
         resources: {
            plasma: {
               uTime: { value: 0, type: 'f32' },
               uIntensity: { value: intensity, type: 'f32' },
               uColorA: { value: rgb(colorA), type: 'vec3<f32>' },
               uColorB: { value: rgb(colorB), type: 'vec3<f32>' },
            },
         },
      });
      this.uniforms = this.resources.plasma.uniforms;
   }

   get time() { return this.uniforms.uTime; }
   set time(v) { this.uniforms.uTime = v; }
}
