#include "framework/logger.h"

#define GLESWRAP_GLES3
#include "gleswrap.h"

#include <SDL_video.h>
#include <cstdio>
#include <string>

static const std::string FUNCTION_PREFIX = "gl";

namespace gles_wrap
{

class Gles3::Gles3Loader
{
  public:
	template <typename T> bool load(T &func_pointer, const std::string &proc_name) const
	{
		auto full_proc_name = FUNCTION_PREFIX + proc_name;
		func_pointer = reinterpret_cast<T>(SDL_GL_GetProcAddress(full_proc_name.c_str()));
		return func_pointer != nullptr;
	}
};

Gles3::Profile Gles3::detectProfile()
{
	Gles3Loader tmp_loader;

	const GLubyte *(GLESWRAP_APIENTRY * LocalGetString)(GLenum name) = nullptr;
	void(GLESWRAP_APIENTRY * LocalGetIntegerv)(GLenum pname, GLint * data) = nullptr;
	const GLubyte *(GLESWRAP_APIENTRY * LocalGetStringi)(GLenum name, GLuint index) = nullptr;
	GLenum(GLESWRAP_APIENTRY * LocalGetError)(void) = nullptr;

	if (!tmp_loader.load(LocalGetString, "GetString"))
	{
		LogInfo("No \"glGetString\" symbol found");
		return Profile::None;
	}
	tmp_loader.load(LocalGetIntegerv, "GetIntegerv");
	tmp_loader.load(LocalGetStringi, "GetStringi");
	tmp_loader.load(LocalGetError, "GetError");

	const auto *versionRaw = reinterpret_cast<const char *>(LocalGetString(VERSION));
	if (!versionRaw)
	{
		LogInfo("glGetString(GL_VERSION) returned null");
		return Profile::None;
	}
	std::string version_string(versionRaw);
	LogInfo("Detected GL_VERSION: \"{0}\"", version_string);

	bool is_es = (version_string.rfind("OpenGL ES ", 0) == 0);

	GLint major = 0;
	GLint minor = 0;
	if (LocalGetIntegerv)
	{
		if (LocalGetError)
		{
			while (LocalGetError() != NO_ERROR)
			{
			}
		}
		LocalGetIntegerv(MAJOR_VERSION, &major);
		LocalGetIntegerv(MINOR_VERSION, &minor);
		if (LocalGetError && LocalGetError() != NO_ERROR)
		{
			major = 0;
			minor = 0;
		}
	}

	if (major == 0)
	{
		const char *verStart = version_string.c_str();
		if (is_es)
		{
			verStart += 10; // strlen("OpenGL ES ")
		}
		if (std::sscanf(verStart, "%d.%d", &major, &minor) != 2)
		{
			LogInfo("Failed to parse OpenGL version from \"{0}\"", version_string);
			return Profile::None;
		}
	}

	LogInfo("Parsed OpenGL version: {0}.{1} ({2})", major, minor, is_es ? "ES" : "Desktop");

	if (is_es)
	{
		if (major >= 3)
		{
			return Profile::GLES3;
		}
		return Profile::None;
	}

	if (major > 3 || (major == 3 && minor >= 3))
	{
		return Profile::DesktopGL33;
	}

	if (major == 3 && LocalGetIntegerv && LocalGetStringi)
	{
		GLint ext_count = 0;
		LocalGetIntegerv(NUM_EXTENSIONS, &ext_count);
		for (GLint i = 0; i < ext_count; i++)
		{
			const auto *ext = reinterpret_cast<const char *>(LocalGetStringi(EXTENSIONS, i));
			if (ext && std::string(ext) == "GL_ARB_ES3_compatibility")
			{
				return Profile::DesktopES3Compat;
			}
		}
	}

	return Profile::None;
}

Gles3::Gles3(Profile profile) : loader(new Gles3Loader()), profile(profile)
{
	LogAssert(profile != Profile::None);
	loader->load(ActiveTexture, "ActiveTexture");
	loader->load(AttachShader, "AttachShader");
	loader->load(BindAttribLocation, "BindAttribLocation");
	loader->load(BindBuffer, "BindBuffer");
	loader->load(BindFramebuffer, "BindFramebuffer");
	loader->load(BindRenderbuffer, "BindRenderbuffer");
	loader->load(BindTexture, "BindTexture");
	loader->load(BlendColor, "BlendColor");
	loader->load(BlendEquation, "BlendEquation");
	loader->load(BlendEquationSeparate, "BlendEquationSeparate");
	loader->load(BlendFunc, "BlendFunc");
	loader->load(BlendFuncSeparate, "BlendFuncSeparate");
	loader->load(BufferData, "BufferData");
	loader->load(BufferSubData, "BufferSubData");
	loader->load(CheckFramebufferStatus, "CheckFramebufferStatus");
	loader->load(Clear, "Clear");
	loader->load(ClearColor, "ClearColor");
	loader->load(ClearDepthf, "ClearDepthf");
	loader->load(ClearStencil, "ClearStencil");
	loader->load(ColorMask, "ColorMask");
	loader->load(CompileShader, "CompileShader");
	loader->load(CompressedTexImage2D, "CompressedTexImage2D");
	loader->load(CompressedTexSubImage2D, "CompressedTexSubImage2D");
	loader->load(CopyTexImage2D, "CopyTexImage2D");
	loader->load(CopyTexSubImage2D, "CopyTexSubImage2D");
	loader->load(CreateProgram, "CreateProgram");
	loader->load(CreateShader, "CreateShader");
	loader->load(CullFace, "CullFace");
	loader->load(DeleteBuffers, "DeleteBuffers");
	loader->load(DeleteFramebuffers, "DeleteFramebuffers");
	loader->load(DeleteProgram, "DeleteProgram");
	loader->load(DeleteRenderbuffers, "DeleteRenderbuffers");
	loader->load(DeleteShader, "DeleteShader");
	loader->load(DeleteTextures, "DeleteTextures");
	loader->load(DepthFunc, "DepthFunc");
	loader->load(DepthMask, "DepthMask");
	loader->load(DepthRangef, "DepthRangef");
	loader->load(DetachShader, "DetachShader");
	loader->load(Disable, "Disable");
	loader->load(DisableVertexAttribArray, "DisableVertexAttribArray");
	loader->load(DrawArrays, "DrawArrays");
	loader->load(DrawElements, "DrawElements");
	loader->load(Enable, "Enable");
	loader->load(EnableVertexAttribArray, "EnableVertexAttribArray");
	loader->load(Finish, "Finish");
	loader->load(Flush, "Flush");
	loader->load(FramebufferRenderbuffer, "FramebufferRenderbuffer");
	loader->load(FramebufferTexture2D, "FramebufferTexture2D");
	loader->load(FrontFace, "FrontFace");
	loader->load(GenBuffers, "GenBuffers");
	loader->load(GenerateMipmap, "GenerateMipmap");
	loader->load(GenFramebuffers, "GenFramebuffers");
	loader->load(GenRenderbuffers, "GenRenderbuffers");
	loader->load(GenTextures, "GenTextures");
	loader->load(GetActiveAttrib, "GetActiveAttrib");
	loader->load(GetActiveUniform, "GetActiveUniform");
	loader->load(GetAttachedShaders, "GetAttachedShaders");
	loader->load(GetAttribLocation, "GetAttribLocation");
	loader->load(GetBooleanv, "GetBooleanv");
	loader->load(GetBufferParameteriv, "GetBufferParameteriv");
	loader->load(GetError, "GetError");
	loader->load(GetFloatv, "GetFloatv");
	loader->load(GetFramebufferAttachmentParameteriv, "GetFramebufferAttachmentParameteriv");
	loader->load(GetIntegerv, "GetIntegerv");
	loader->load(GetProgramiv, "GetProgramiv");
	loader->load(GetProgramInfoLog, "GetProgramInfoLog");
	loader->load(GetRenderbufferParameteriv, "GetRenderbufferParameteriv");
	loader->load(GetShaderiv, "GetShaderiv");
	loader->load(GetShaderInfoLog, "GetShaderInfoLog");
	loader->load(GetShaderPrecisionFormat, "GetShaderPrecisionFormat");
	loader->load(GetShaderSource, "GetShaderSource");
	loader->load(GetString, "GetString");
	loader->load(GetTexParameterfv, "GetTexParameterfv");
	loader->load(GetTexParameteriv, "GetTexParameteriv");
	loader->load(GetUniformfv, "GetUniformfv");
	loader->load(GetUniformiv, "GetUniformiv");
	loader->load(GetUniformLocation, "GetUniformLocation");
	loader->load(GetVertexAttribfv, "GetVertexAttribfv");
	loader->load(GetVertexAttribiv, "GetVertexAttribiv");
	loader->load(GetVertexAttribPointerv, "GetVertexAttribPointerv");
	loader->load(Hint, "Hint");
	loader->load(IsBuffer, "IsBuffer");
	loader->load(IsEnabled, "IsEnabled");
	loader->load(IsFramebuffer, "IsFramebuffer");
	loader->load(IsProgram, "IsProgram");
	loader->load(IsRenderbuffer, "IsRenderbuffer");
	loader->load(IsShader, "IsShader");
	loader->load(IsTexture, "IsTexture");
	loader->load(LineWidth, "LineWidth");
	loader->load(LinkProgram, "LinkProgram");
	loader->load(PixelStorei, "PixelStorei");
	loader->load(PolygonOffset, "PolygonOffset");
	loader->load(ReadPixels, "ReadPixels");
	loader->load(ReleaseShaderCompiler, "ReleaseShaderCompiler");
	loader->load(RenderbufferStorage, "RenderbufferStorage");
	loader->load(SampleCoverage, "SampleCoverage");
	loader->load(Scissor, "Scissor");
	loader->load(ShaderBinary, "ShaderBinary");
	loader->load(ShaderSource, "ShaderSource");
	loader->load(StencilFunc, "StencilFunc");
	loader->load(StencilFuncSeparate, "StencilFuncSeparate");
	loader->load(StencilMask, "StencilMask");
	loader->load(StencilMaskSeparate, "StencilMaskSeparate");
	loader->load(StencilOp, "StencilOp");
	loader->load(StencilOpSeparate, "StencilOpSeparate");
	loader->load(TexImage2D, "TexImage2D");
	loader->load(TexParameterf, "TexParameterf");
	loader->load(TexParameterfv, "TexParameterfv");
	loader->load(TexParameteri, "TexParameteri");
	loader->load(TexParameteriv, "TexParameteriv");
	loader->load(TexSubImage2D, "TexSubImage2D");
	loader->load(Uniform1f, "Uniform1f");
	loader->load(Uniform1fv, "Uniform1fv");
	loader->load(Uniform1i, "Uniform1i");
	loader->load(Uniform1iv, "Uniform1iv");
	loader->load(Uniform2f, "Uniform2f");
	loader->load(Uniform2fv, "Uniform2fv");
	loader->load(Uniform2i, "Uniform2i");
	loader->load(Uniform2iv, "Uniform2iv");
	loader->load(Uniform3f, "Uniform3f");
	loader->load(Uniform3fv, "Uniform3fv");
	loader->load(Uniform3i, "Uniform3i");
	loader->load(Uniform3iv, "Uniform3iv");
	loader->load(Uniform4f, "Uniform4f");
	loader->load(Uniform4fv, "Uniform4fv");
	loader->load(Uniform4i, "Uniform4i");
	loader->load(Uniform4iv, "Uniform4iv");
	loader->load(UniformMatrix2fv, "UniformMatrix2fv");
	loader->load(UniformMatrix3fv, "UniformMatrix3fv");
	loader->load(UniformMatrix4fv, "UniformMatrix4fv");
	loader->load(UseProgram, "UseProgram");
	loader->load(ValidateProgram, "ValidateProgram");
	loader->load(VertexAttrib1f, "VertexAttrib1f");
	loader->load(VertexAttrib1fv, "VertexAttrib1fv");
	loader->load(VertexAttrib2f, "VertexAttrib2f");
	loader->load(VertexAttrib2fv, "VertexAttrib2fv");
	loader->load(VertexAttrib3f, "VertexAttrib3f");
	loader->load(VertexAttrib3fv, "VertexAttrib3fv");
	loader->load(VertexAttrib4f, "VertexAttrib4f");
	loader->load(VertexAttrib4fv, "VertexAttrib4fv");
	loader->load(VertexAttribPointer, "VertexAttribPointer");
	loader->load(Viewport, "Viewport");

	loader->load(ReadBuffer, "ReadBuffer");
	loader->load(DrawRangeElements, "DrawRangeElements");
	loader->load(TexImage3D, "TexImage3D");
	loader->load(TexSubImage3D, "TexSubImage3D");
	loader->load(CopyTexSubImage3D, "CopyTexSubImage3D");
	loader->load(CompressedTexImage3D, "CompressedTexImage3D");
	loader->load(CompressedTexSubImage3D, "CompressedTexSubImage3D");
	loader->load(GenQueries, "GenQueries");
	loader->load(DeleteQueries, "DeleteQueries");
	loader->load(IsQuery, "IsQuery");
	loader->load(BeginQuery, "BeginQuery");
	loader->load(EndQuery, "EndQuery");
	loader->load(GetQueryiv, "GetQueryiv");
	loader->load(GetQueryObjectuiv, "GetQueryObjectuiv");
	loader->load(UnmapBuffer, "UnmapBuffer");
	loader->load(GetBufferPointerv, "GetBufferPointerv");
	loader->load(DrawBuffers, "DrawBuffers");
	loader->load(UniformMatrix2x3fv, "UniformMatrix2x3fv");
	loader->load(UniformMatrix3x2fv, "UniformMatrix3x2fv");
	loader->load(UniformMatrix2x4fv, "UniformMatrix2x4fv");
	loader->load(UniformMatrix4x2fv, "UniformMatrix4x2fv");
	loader->load(UniformMatrix3x4fv, "UniformMatrix3x4fv");
	loader->load(UniformMatrix4x3fv, "UniformMatrix4x3fv");
	loader->load(BlitFramebuffer, "BlitFramebuffer");
	loader->load(RenderbufferStorageMultisample, "RenderbufferStorageMultisample");
	loader->load(FramebufferTextureLayer, "FramebufferTextureLayer");
	loader->load(MapBufferRange, "MapBufferRange");
	loader->load(FlushMappedBufferRange, "FlushMappedBufferRange");
	loader->load(BindVertexArray, "BindVertexArray");
	loader->load(DeleteVertexArrays, "DeleteVertexArrays");
	loader->load(GenVertexArrays, "GenVertexArrays");
	loader->load(IsVertexArray, "IsVertexArray");
	loader->load(GetIntegeri_v, "GetIntegeri_v");
	loader->load(BeginTransformFeedback, "BeginTransformFeedback");
	loader->load(EndTransformFeedback, "EndTransformFeedback");
	loader->load(BindBufferRange, "BindBufferRange");
	loader->load(BindBufferBase, "BindBufferBase");
	loader->load(TransformFeedbackVaryings, "TransformFeedbackVaryings");
	loader->load(GetTransformFeedbackVarying, "GetTransformFeedbackVarying");
	loader->load(VertexAttribIPointer, "VertexAttribIPointer");
	loader->load(GetVertexAttribIiv, "GetVertexAttribIiv");
	loader->load(GetVertexAttribIuiv, "GetVertexAttribIuiv");
	loader->load(VertexAttribI4i, "VertexAttribI4i");
	loader->load(VertexAttribI4ui, "VertexAttribI4ui");
	loader->load(VertexAttribI4iv, "VertexAttribI4iv");
	loader->load(VertexAttribI4uiv, "VertexAttribI4uiv");
	loader->load(GetUniformuiv, "GetUniformuiv");
	loader->load(GetFragDataLocation, "GetFragDataLocation");
	loader->load(Uniform1ui, "Uniform1ui");
	loader->load(Uniform2ui, "Uniform2ui");
	loader->load(Uniform3ui, "Uniform3ui");
	loader->load(Uniform4ui, "Uniform4ui");
	loader->load(Uniform1uiv, "Uniform1uiv");
	loader->load(Uniform2uiv, "Uniform2uiv");
	loader->load(Uniform3uiv, "Uniform3uiv");
	loader->load(Uniform4uiv, "Uniform4uiv");
	loader->load(ClearBufferiv, "ClearBufferiv");
	loader->load(ClearBufferuiv, "ClearBufferuiv");
	loader->load(ClearBufferfv, "ClearBufferfv");
	loader->load(ClearBufferfi, "ClearBufferfi");
	loader->load(GetStringi, "GetStringi");
	loader->load(CopyBufferSubData, "CopyBufferSubData");
	loader->load(GetUniformIndices, "GetUniformIndices");
	loader->load(GetActiveUniformsiv, "GetActiveUniformsiv");

	loader->load(GetUniformBlockIndex, "GetUniformBlockIndex");
	loader->load(GetActiveUniformBlockiv, "GetActiveUniformBlockiv");
	loader->load(GetActiveUniformBlockName, "GetActiveUniformBlockName");
	loader->load(UniformBlockBinding, "UniformBlockBinding");
	loader->load(DrawArraysInstanced, "DrawArraysInstanced");
	loader->load(DrawElementsInstanced, "DrawElementsInstanced");
	loader->load(FenceSync, "FenceSync");
	loader->load(IsSync, "IsSync");
	loader->load(DeleteSync, "DeleteSync");
	loader->load(ClientWaitSync, "ClientWaitSync");
	loader->load(WaitSync, "WaitSync");
	loader->load(GetInteger64v, "GetInteger64v");
	loader->load(GetSynciv, "GetSynciv");
	loader->load(GetInteger64i_v, "GetInteger64i_v");
	loader->load(GetBufferParameteri64v, "GetBufferParameteri64v");
	loader->load(GenSamplers, "GenSamplers");
	loader->load(DeleteSamplers, "DeleteSamplers");
	loader->load(IsSampler, "IsSampler");
	loader->load(BindSampler, "BindSampler");
	loader->load(SamplerParameteri, "SamplerParameteri");
	loader->load(SamplerParameteriv, "SamplerParameteriv");
	loader->load(SamplerParameterf, "SamplerParameterf");
	loader->load(SamplerParameterfv, "SamplerParameterfv");
	loader->load(GetSamplerParameteriv, "GetSamplerParameteriv");
	loader->load(GetSamplerParameterfv, "GetSamplerParameterfv");
	loader->load(VertexAttribDivisor, "VertexAttribDivisor");
	loader->load(BindTransformFeedback, "BindTransformFeedback");
	loader->load(DeleteTransformFeedbacks, "DeleteTransformFeedbacks");
	loader->load(GenTransformFeedbacks, "GenTransformFeedbacks");
	loader->load(IsTransformFeedback, "IsTransformFeedback");
	loader->load(PauseTransformFeedback, "PauseTransformFeedback");
	loader->load(ResumeTransformFeedback, "ResumeTransformFeedback");
	loader->load(GetProgramBinary, "GetProgramBinary");
	loader->load(ProgramBinary, "ProgramBinary");
	loader->load(ProgramParameteri, "ProgramParameteri");
	loader->load(InvalidateFramebuffer, "InvalidateFramebuffer");
	loader->load(InvalidateSubFramebuffer, "InvalidateSubFramebuffer");
	loader->load(TexStorage2D, "TexStorage2D");
	loader->load(TexStorage3D, "TexStorage3D");
	loader->load(GetInternalformativ, "GetInternalformativ");

	auto safeGetString = [this](GLenum name) -> std::string
	{
		if (!this->GetString)
			return "";
		const auto *s = reinterpret_cast<const char *>(this->GetString(name));
		return s ? std::string(s) : "";
	};
	this->VersionString = safeGetString(VERSION);
	this->VendorString = safeGetString(VENDOR);
	this->RendererString = safeGetString(RENDERER);
	this->ShadingLanguageVersionString = safeGetString(SHADING_LANGUAGE_VERSION);

	LogInfo("GL_VENDOR: \"{0}\"", this->VendorString);
	LogInfo("GL_RENDERER: \"{0}\"", this->RendererString);
	LogInfo("GL_VERSION: \"{0}\"", this->VersionString);
	LogInfo("GL_SHADING_LANGUAGE_VERSION: \"{0}\"", this->ShadingLanguageVersionString);

	// Use glGetStringi rather than glGetString(GL_EXTENSIONS) which is invalid in Core Profile.
	if (this->GetIntegerv && this->GetStringi)
	{
		GLint extension_count = 0;
		this->GetIntegerv(NUM_EXTENSIONS, &extension_count);

		for (int i = 0; i < extension_count; i++)
		{
			const auto *ext = reinterpret_cast<const char *>(this->GetStringi(EXTENSIONS, i));
			if (ext)
			{
				this->Extensions.insert(ext);
				if (!this->ExtensionString.empty())
					this->ExtensionString += ' ';
				this->ExtensionString += ext;
			}
		}
	}

	this->KHR_debug = {this};
}

bool Gles3::hasRequiredFunctions() const
{
#define REQUIRE_GL_FN(name)                                                                        \
	if (!this->name)                                                                               \
	{                                                                                              \
		LogWarning("Required OpenGL function gl" #name " could not be loaded");                    \
		return false;                                                                              \
	}
	REQUIRE_GL_FN(ActiveTexture);
	REQUIRE_GL_FN(AttachShader);
	REQUIRE_GL_FN(BindBuffer);
	REQUIRE_GL_FN(BindFramebuffer);
	REQUIRE_GL_FN(BindTexture);
	REQUIRE_GL_FN(BindVertexArray);
	REQUIRE_GL_FN(BlendFuncSeparate);
	REQUIRE_GL_FN(BufferData);
	REQUIRE_GL_FN(BufferSubData);
	REQUIRE_GL_FN(CheckFramebufferStatus);
	REQUIRE_GL_FN(Clear);
	REQUIRE_GL_FN(ClearColor);
	REQUIRE_GL_FN(CompileShader);
	REQUIRE_GL_FN(CreateProgram);
	REQUIRE_GL_FN(CreateShader);
	REQUIRE_GL_FN(DeleteBuffers);
	REQUIRE_GL_FN(DeleteFramebuffers);
	REQUIRE_GL_FN(DeleteProgram);
	REQUIRE_GL_FN(DeleteShader);
	REQUIRE_GL_FN(DeleteTextures);
	REQUIRE_GL_FN(DeleteVertexArrays);
	REQUIRE_GL_FN(DrawArrays);
	REQUIRE_GL_FN(DrawArraysInstanced);
	REQUIRE_GL_FN(Enable);
	REQUIRE_GL_FN(EnableVertexAttribArray);
	REQUIRE_GL_FN(FramebufferTexture2D);
	REQUIRE_GL_FN(GenBuffers);
	REQUIRE_GL_FN(GenFramebuffers);
	REQUIRE_GL_FN(GenTextures);
	REQUIRE_GL_FN(GenVertexArrays);
	REQUIRE_GL_FN(GetFloatv);
	REQUIRE_GL_FN(GetIntegerv);
	REQUIRE_GL_FN(GetProgramInfoLog);
	REQUIRE_GL_FN(GetProgramiv);
	REQUIRE_GL_FN(GetShaderInfoLog);
	REQUIRE_GL_FN(GetShaderiv);
	REQUIRE_GL_FN(GetUniformLocation);
	REQUIRE_GL_FN(LineWidth);
	REQUIRE_GL_FN(LinkProgram);
	REQUIRE_GL_FN(PixelStorei);
	REQUIRE_GL_FN(ReadPixels);
	REQUIRE_GL_FN(ShaderSource);
	REQUIRE_GL_FN(TexImage2D);
	REQUIRE_GL_FN(TexImage3D);
	REQUIRE_GL_FN(TexParameteri);
	REQUIRE_GL_FN(TexSubImage3D);
	REQUIRE_GL_FN(Uniform1i);
	REQUIRE_GL_FN(Uniform2f);
	REQUIRE_GL_FN(UseProgram);
	REQUIRE_GL_FN(VertexAttribDivisor);
	REQUIRE_GL_FN(VertexAttribIPointer);
	REQUIRE_GL_FN(VertexAttribPointer);
	REQUIRE_GL_FN(Viewport);
#undef REQUIRE_GL_FN
	return true;
}

Gles3::~Gles3() { delete this->loader; }

Gles3::KhrDebug::KhrDebug(const Gles3 *parent) : supported(false), name("GL_KHR_debug")
{
	if (!parent)
		return;
	if (!parent->Extensions.count(name))
	{
		LogInfo("Extension {0} not supported", name.c_str());
		return;
	}
	std::string func_suffix;

	// According to the KHR_debug spec:
	//"""
	//    NOTE: when implemented in an OpenGL ES context, all entry points defined
	//    by this extension must have a "KHR" suffix. When implemented in an
	//    OpenGL context, all entry points must have NO suffix, as shown below.
	//"""
	if (parent->profile == Profile::GLES3)
	{
		func_suffix = "KHR";
	}
	parent->loader->load(DebugMessageControl, "DebugMessageControl" + func_suffix);
	parent->loader->load(DebugMessageInsert, "DebugMessageInsert" + func_suffix);
	parent->loader->load(DebugMessageCallback, "DebugMessageCallback" + func_suffix);
	parent->loader->load(GetDebugMessageLog, "GetDebugMessageLog" + func_suffix);
	parent->loader->load(GetPointerv, "GetPointerv" + func_suffix);
	parent->loader->load(PushDebugGroup, "PushDebugGroup" + func_suffix);
	parent->loader->load(PopDebugGroup, "PopDebugGroup" + func_suffix);
	parent->loader->load(ObjectLabel, "ObjectLabel" + func_suffix);
	parent->loader->load(GetObjectLabel, "GetObjectLabel" + func_suffix);
	parent->loader->load(ObjectPtrLabel, "ObjectPtrLabel" + func_suffix);
	parent->loader->load(GetObjectPtrLabel, "GetObjectPtrLabel" + func_suffix);
	if (DebugMessageCallback)
	{
		LogInfo("Extension {0} supported", name.c_str());
		this->supported = true;
	}
	else
	{
		LogInfo("Extension {0} advertised but DebugMessageCallback unavailable", name.c_str());
	}
}

} // namespace gles_wrap
