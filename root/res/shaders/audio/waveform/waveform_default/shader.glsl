#version 310 es

layout(local_size_x = 64, local_size_y = 1) in;

layout(rgba8, binding = 0) uniform writeonly highp image2D outputTexture;

layout(std430, binding = 1) readonly buffer WaveformBuffer {
    float samples[];
};

uniform int sampleCount;
uniform float minVal;
uniform float maxVal;
uniform float overlapRatio;

void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(outputTexture);

    if (pixel.x >= size.x) {
        return;
    }

    vec4 backgroundColor = vec4(0.1, 0.1, 0.1, 1.0);
    vec4 waveformColor = vec4(0.3, 0.4, 0.8, 1.0);

    if (sampleCount <= 0 || maxVal <= minVal) {
        for (int i = 0; i < size.y; i++){
            imageStore(outputTexture, ivec2(pixel.x, i), backgroundColor);
        }
        return;
    }

    float valueRange = maxVal - minVal;
    float centerValue = (minVal + maxVal) * 0.5;

    float samplesPerPixel = float(sampleCount) / float(size.x);

    float centerSampleF = (float(pixel.x) + 0.5) * samplesPerPixel;
    float startSampleF = centerSampleF - samplesPerPixel * (overlapRatio + 1.0) * 0.5;
    float endSampleF = centerSampleF + samplesPerPixel * (overlapRatio + 1.0) * 0.5;

    int startSample = clamp(int(floor(startSampleF)), 0, sampleCount - 1);
    int endSample = clamp(int(ceil(endSampleF)), startSample + 1, sampleCount);

    float binTotal = 0.0;
    float binMin = samples[startSample];
    float binMax = samples[startSample];

    float tempVal = 0.0;

    for (int i = startSample; i < endSample; i++) {
        tempVal = samples[i];
        binTotal += tempVal;
        if (tempVal < binMin){
            binMin = tempVal;
        }
        if (tempVal > binMax){
            binMax = tempVal;
        }
    }

    float normalizedAvg = (float(binTotal) / float(endSample - startSample) - minVal) / valueRange;
    float normalizedMin = (binMin - minVal) / valueRange;
    float normalizedMax = (binMax - minVal) / valueRange;
    float waveformYMin = (1.0 - normalizedMin) * float(size.y - 1);
    float waveformYMax = (1.0 - normalizedMax) * float(size.y - 1);

    float centerNormalized = (centerValue - minVal) / valueRange;

    vec4 color;

    for (int i = 0; i < size.y; i++){
        color = backgroundColor;
        if (float(i) >= waveformYMax && float(i) <= waveformYMin) {
            color = waveformColor;
        }
        imageStore(outputTexture, ivec2(pixel.x, i), color);
    }
}