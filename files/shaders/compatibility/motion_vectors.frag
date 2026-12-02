#version 120

varying vec2 uv;

uniform sampler2D depthTex;
uniform sampler2D firstPersonDepthTex;
uniform mat4 reprojectionMatrix;
uniform bool historyReset;
uniform bool firstPersonValid;

// Camera motion only: every pixel is reprojected at its opaque depth into the previous frame.
// The result is the offset to the previous position in UV units, prevUV = uv + motion,
// in GL texture orientation (y up).
void main()
{
    if (historyReset)
    {
        gl_FragColor = vec4(0.0);
        return;
    }

    // First-person geometry is attached to the camera. Its depth buffer is cleared to the far plane.
    if (firstPersonValid)
    {
        float firstPersonDepth = texture2D(firstPersonDepthTex, uv).r;
#if @reverseZ
        if (firstPersonDepth > 0.0)
#else
        if (firstPersonDepth < 1.0)
#endif
        {
            gl_FragColor = vec4(0.0);
            return;
        }
    }

    float depth = texture2D(depthTex, uv).r;
#if @reverseZ
    vec4 clip = vec4(uv * 2.0 - 1.0, depth, 1.0);
#else
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
#endif

    vec4 previous = reprojectionMatrix * clip;
    vec2 previousUV = previous.xy / previous.w * 0.5 + 0.5;

    gl_FragColor = vec4(previousUV - uv, 0.0, 0.0);
}
