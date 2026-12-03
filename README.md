# sc_glsl

**Still under heavy development**

Embedds a glfw renderer into scsynth.
Currently macOS only.

Some features 

* Pass UGen values to shaders
* Compile and replace shaders on the fly
* Create FBOs and attach shaders on them through SuperCollier UGens

## Demo

```supercollider
s.boot;

// create a fbo
~fbo = GLSLBus(server: s, width: 1280, height: 720);

// blit the fbo to a window
~fbo.show;

// define a simple shader on the server
(
GLSLDef(\x, "
#version 410 core

uniform float u_p0;  // r
uniform float u_p1;  // g
uniform float u_p2;  // b

out vec4 fragColor;

void main() {
  float r = u_p0;
  float g = u_p1;
  float b = u_p2;

  fragColor = vec4(r, g, b, 1.0);
}
").send;
)

// spawn a new synth which writes to the fbo
// of the window with the shader we created
(
Ndef(\x, {
	var pitch = SinOscFB.kr(0.5, 0.5);
	var amp = LFPulse.kr(SinOsc.kr(0.3, 0.6).exprange(1, 10), width: 0.5);
	var fb = SinOscFB.kr(0.6, 0.8);
	
	// create a render pass
	GLSLPass.kr(
		out: ~fbo,
		def: \x,
		params: [pitch.unipolar, amp, fb.unipolar],
	);
	
	SinOscFB.ar(pitch.exprange(200, 400), fb) * amp.dup * 0.2;
}).play;
)


// now define another shader which consumes the just created fbo
// and stencils out a square
(
GLSLDef(\y, "
#version 410 core

uniform vec2 u_resolution;

uniform sampler2D u_tex0;  // FBO 0
uniform float u_p0;  // center x
uniform float u_p1;  // center y
uniform float u_p2;  // half-size

out vec4 fragColor;

void main() {
  vec2 texUV = gl_FragCoord.xy / u_resolution;
  vec2 uv = (gl_FragCoord.xy * 2.0 - u_resolution) / u_resolution.y;

  vec2 d = abs(uv - vec2(u_p0, u_p1));
  float inside = step(max(d.x, d.y), u_p2);

  fragColor = texture(u_tex0, texUV) * inside;
}
").send;
)

~otherFbo = GLSLBus();

(
Ndef(\y, {
	var pitch = SinOscFB.kr(0.5, 0.5);
	var amp = LFPulse.kr(SinOsc.kr(0.3, 0.6).exprange(1, 10), width: 0.5);
	var fb = SinOscFB.kr(0.6, 0.8);
	
	// create a render pass for the other fbo
	GLSLPass.kr(
		out: ~otherFbo,
		def: \y,
		params: [pitch.unipolar, fb.unipolar, amp],
		in: [~fbo.index],  // pass fbo as input
	);
	
	SinOscFB.ar(pitch.exprange(400, 800), fb) * amp.dup * 0.2;
}).play;
)

// switch to other fbo
~otherFbo.show;

// switch between both fbos
~fbo.show;

```

## ToDo

* [ ] Docs
* [ ] Re-open a closed window
* [ ] Buffer access (new Freqscope etc.)
* [ ] Texture loading
* [ ] Account for HiDPI
* [ ] Add multi window support
* [ ] Fix crash when dragging windows between screens
* [ ] Support for Linux and Windows
* [ ] Add high-level library (maybe out of scope?)
* [ ] Feedback support for FBOs

## License

GPL-3.0
