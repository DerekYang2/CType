#include <string>
#include "globals.h"
#include "ShaderEmbed.h"

extern "C" unsigned int rlGetShaderIdDefault(void);

bool curve_shader_ready = false;

void load_sdf_shader()
{
    char *vShaderStr = NULL;
    const char* fShaderStr =
                "#version 330\n"
                "// Input vertex attributes (from vertex shader)\n"
                "in vec2 fragTexCoord;\n"
                "in vec4 fragColor;\n"
                "// Input uniform values\n"
                "uniform sampler2D texture0;\n"
                "uniform vec4 colDiffuse;\n"
                "// Output fragment color\n"
                "out vec4 finalColor;\n"
                "void main()\n"
                "{\n"
                "    // Clean half-pixel analytical SDF antialiasing (used strictly for >30px SDF text)\n"
                "    float d = texture(texture0, fragTexCoord).a - 0.5;\n"
                "    float w = max(0.55 * length(vec2(dFdx(d), dFdy(d))), 0.001);\n"
                "    float alpha = smoothstep(-w, w, d);\n"
                "    finalColor = vec4(fragColor.rgb, fragColor.a * alpha);\n"
                "}\n\0";
    shader = LoadShaderFromMemory(vShaderStr, fShaderStr);
}

void load_curve_shader()
{
    char *vShaderStr = NULL;
    const char* fShaderStr =
                "#version 330\n"
                "in vec2 fragTexCoord;\n"
                "in vec4 fragColor;\n"
                "out vec4 finalColor;\n"
                "void main()\n"
                "{\n"
                "    float distFromCenter = abs(fragTexCoord.y - 0.5) * 2.0;\n"
                "    float aa = max(length(vec2(dFdx(fragTexCoord.y), dFdy(fragTexCoord.y))) * 2.0, 0.0001);\n"
                "    float alpha = 1.0 - smoothstep(max(0.0, 1.0 - aa), 1.0, distFromCenter);\n"
                "    finalColor = vec4(fragColor.rgb, fragColor.a * alpha);\n"
                "}\n\0";
    curve_shader = LoadShaderFromMemory(vShaderStr, fShaderStr);
    curve_shader_ready = (curve_shader.id != 0 && curve_shader.id != rlGetShaderIdDefault());
    if (!curve_shader_ready)
    {
        // LoadShaderFromMemory allocates a separate 32-int locs array even when falling back to rlGetShaderIdDefault();
        // UnloadShader() skips freeing locs for the default shader ID, so release it explicitly here.
        if (curve_shader.locs != nullptr)
            MemFree(curve_shader.locs);
        curve_shader = { 0 };
    }
}
