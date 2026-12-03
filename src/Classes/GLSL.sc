GLSLPass : UGen {
	*kr {|out, def, in, params|
		var signals;

		var defNum = case
		{ def.isKindOf(GLSLDef) } { def.number }
		{ def.isKindOf(Integer) } { def }
		{ def.isKindOf(Symbol) } { GLSLDef.getNumber(def) }
		{ def.isKindOf(String) } { GLSLDef.getNumber(def.asSymbol) }
		{ Error("invalid input for def").throw; };

		in = in.asArray;
		params = params.asArray;
		signals = in ++ params;

		^this.multiNew(
			\control,
			out,
			defNum,
			in.size,
			params.size,
			*signals,
		);
	}

	init { |...theInputs|
		inputs = theInputs;
		// @todo how to make this 0?
		^this.initOutputs(1, rate);
	}

	hasSideEffect { ^true; }
}

// is essentialle a FBO
GLSLBus {
	classvar <>counter = 0;

	var <>server;
	var <>width;
	var <>height;

	var <>index;

	*new {|server, width=1280, height=720|
		var res = super.newCopyArgs(server ? Server.default, width, height, counter);
		counter = counter + 1;
		^res.init;
	}

	init {
		this.prRegister;
	}

	asUGenInput {
		^index;
	}

	prRegister {
		"Send server cmd to register".postln;
		server.sendMsg(*GLSLBus.registerFBOCmd(index, width, height).postln);
	}

	*registerFBOCmd {|index, width, height|
		^[
			\cmd,
			\glslFboAdd,
			index.asInteger,
			width.asInteger,
			height.asInteger,
		]
	}

	free {
		server.sendMsg(*GLSLBus.freeFBOCmd(index));
	}

	*freeFBOCmd {|index|
		^[
			\cmd,
			\glslFboFree,
			index.asInteger
		]
	}

	show {|width=1280, height=720|
		server.sendMsg(*GLSLBus.showCmd(index, width, height));
	}

	*showCmd {|index, width, height|
		^[
			\cmd,
			\glslShow,
			index,
			width,
			height,
		]
	}

	*hide { |server|
		server = server ? Server.default;
		server.sendMsg(*GLSLBus.hideCmd);
	}

	*hideCmd {
		^[
			\cmd,
			\glslHide,
		]
	}
}

// shader def
GLSLDef {
	classvar <>all;
	classvar <>counter = 0;

	var <>name;
	var <>code;
	var <>number;

	*initClass {
		all = ();
	}

	*new {|name, code|
		var res = super.newCopyArgs(name.asSymbol, code.asString, counter).init;
		counter = counter + 1;
		all[name] = res;
		^res.init;
	}

	*getNumber {|name|
		^all[name.asSymbol].number;
	}

	init {
		all[name] = this;
		number = counter;
		counter = counter + 1;
	}

	send {|server|
		server = server ? Server.default;
		server.sendMsg(*GLSLDef.sendCmd(number, code).postln);
	}

	*sendCmd { |number, code|
		^[
			\cmd,
			\glslAddShader,
			number,
			code,
		]
	}
}
