#version 310 es

// @TODO: add configurable segments (# bars, freq range per bar)

layout(local_size_x = 64, local_size_y = 1) in;

layout(rgba8, binding = 0) uniform writeonly highp image2D outputTexture;

layout(std430, binding = 1) readonly buffer FftBuffer {
    float samples[];
};

layout(std430, binding = 2) readonly buffer HoldBuffer {
    float holdSamples[];
};

uniform int sampleCount;
uniform float minVal;
uniform float maxVal;

void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(outputTexture);

    if (pixel.x >= size.x) {
        return;
    }

    vec4 backgroundColor = vec4(0.1, 0.1, 0.1, 1.0);
    vec4 lineColor = vec4(0.3, 0.4, 0.8, 1.0);
    vec4 holdColor = vec4(0.8, 0.8, 0.8, 1.0);
    vec4 color = backgroundColor;

    if (sampleCount <= 0 || maxVal <= minVal) {
        for (int i = 0; i < size.y; i++){
            imageStore(outputTexture, ivec2(pixel.x, i), backgroundColor);
        }
        return;
    }

    float valueRange = maxVal - minVal;

    float samplesPerPixel = float(sampleCount) / float(size.x);

    if (samplesPerPixel > 1.0f) {
        float centerSampleF = (float(pixel.x) + 0.5) * samplesPerPixel;
        float startSampleF = centerSampleF - samplesPerPixel * 0.5;
        float endSampleF = centerSampleF + samplesPerPixel * 0.5;

        int startSample = clamp(int(floor(startSampleF)), 0, sampleCount - 1);
        int endSample = clamp(int(ceil(endSampleF)), startSample + 1, sampleCount);

        float binMin = samples[startSample];
        float binMax = samples[startSample];

        float holdBinMin = holdSamples[startSample];
        float holdBinMax = holdSamples[startSample];

        float tempVal = 0.0;

        for (int i = startSample; i < endSample; i++) {
            tempVal = samples[i];
            if (tempVal < binMin){
                binMin = tempVal;
            }
            if (tempVal > binMax){
                binMax = tempVal;
            }
            tempVal = holdSamples[i];
            if (tempVal < holdBinMin){
                holdBinMin = tempVal;
            }
            if (tempVal > holdBinMax){
                holdBinMax = tempVal;
            }
        }

        float normalizedMin = (binMin - minVal) / valueRange;
        float normalizedMax = (binMax - minVal) / valueRange;
        float yMin = (1.0 - normalizedMin) * float(size.y - 1);
        float yMax = (1.0 - normalizedMax) * float(size.y - 1);

        float holdNormalizedMin = (holdBinMin - minVal) / valueRange;
        float holdNormalizedMax = (holdBinMax - minVal) / valueRange;
        float holdYMin = (1.0 - holdNormalizedMin) * float(size.y - 1);
        float holdYMax = (1.0 - holdNormalizedMax) * float(size.y - 1);

        for (int i = 0; i < size.y; i++){
            color = backgroundColor;
            if (i >= int(round(holdYMax)) && i <= int(round(holdYMin))){
                color = holdColor;
            } else if (i >= int(round(yMax)) && i <= int(round(yMin))) {
                color = lineColor;
            }
            imageStore(outputTexture, ivec2(pixel.x, i), color);
        }

    } else {
        float centerSampleF = float(sampleCount) / float(size.x) * float(pixel.x);
        int sampleLo = int(floor(centerSampleF));
        int sampleHi = int(ceil(centerSampleF));

        float valLo = samples[sampleLo];
        float valHi = samples[sampleHi];

        float holdValLo = holdSamples[sampleLo];
        float holdValHi = holdSamples[sampleHi];

        vec2 pxLo = vec2(float(sampleLo) / float(sampleCount) * float(size.x), (1.0f - (valLo - minVal) / valueRange) * float(size.y - 1));
        vec2 pxHi = vec2(float(sampleHi) / float(sampleCount) * float(size.x), (1.0f - (valHi - minVal) / valueRange) * float(size.y - 1));

        vec2 holdPxLo = vec2(float(sampleLo) / float(sampleCount) * float(size.x), (1.0f - (holdValLo - minVal) / valueRange) * float(size.y - 1));
        vec2 holdPxHi = vec2(float(sampleHi) / float(sampleCount) * float(size.x), (1.0f - (holdValHi - minVal) / valueRange) * float(size.y - 1));

        for (int i = 0; i < size.y; i++){
            color = backgroundColor;

            float dist = abs((pxHi.y - pxLo.y) * float(pixel.x) - (pxHi.x - pxLo.x) * float(i) + pxHi.x * pxLo.y - pxHi.y * pxLo.x) /
            sqrt((pxHi.y - pxLo.y) * (pxHi.y - pxLo.y) + (pxHi.x - pxLo.x) * (pxHi.x - pxLo.x));

            float holdDist = abs((holdPxHi.y - holdPxLo.y) * float(pixel.x) - (holdPxHi.x - holdPxLo.x) * float(i) + holdPxHi.x * holdPxLo.y - holdPxHi.y * holdPxLo.x) /
            sqrt((holdPxHi.y - holdPxLo.y) * (holdPxHi.y - holdPxLo.y) + (holdPxHi.x - holdPxLo.x) * (holdPxHi.x - holdPxLo.x));

            if (min(dist, holdDist) <= 0.5f){
                if (dist < holdDist) {
                    color = lineColor;
                } else {
                    color = holdColor;
                }
            }
            imageStore(outputTexture, ivec2(pixel.x, i), color);
        }
    }
}