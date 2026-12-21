#version 310 es

layout(local_size_x = 1, local_size_y = 64) in;

layout(rgba8, binding = 0) uniform writeonly highp image2D outputTexture;

layout(std430, binding = 1) readonly buffer WfBuffer {
    float samples[];
};

layout(std430, binding = 2) readonly buffer colorMap {
    uint colors[];
};

uniform int rows;
uniform int rowSize;
uniform int colorMapSize;
uniform float minVal;
uniform float maxVal;
uniform float minFreq;
uniform float maxFreq;
uniform bool logScale;

void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(outputTexture);

    if (pixel.x >= size.x || pixel.y >= size.y) {
        return;
    }

    vec4 backgroundColor = vec4(0.1f, 0.1f, 0.1f, 1.0f);
    vec4 color = backgroundColor;

    if (rowSize <= 0 || rows <= 0 || maxVal <= minVal) {
        imageStore(outputTexture, pixel, backgroundColor);
        return;
    }

    float valueRange = maxVal - minVal;

    float t = (float(pixel.x) + 0.5) / float(size.x);

    float centerXNorm;
    float samplesPerPixel;

    if (logScale) {
        float logRange = log(maxFreq / minFreq);
        float freq = minFreq * exp(t * logRange);

        centerXNorm = freq / maxFreq;
        samplesPerPixel = (float(rowSize) / float(size.x)) * centerXNorm * logRange;
    } else {
        centerXNorm = t;
        samplesPerPixel = float(rowSize) / float(size.x);
    }

    float rowsPerPixel = float(rows) / float(size.y);

    float centerSample = centerXNorm * float(rowSize);

    float sigmaX = max(0.7f, samplesPerPixel * 0.5f);
    int sFirst = clamp(int(floor(centerSample - 3.0f * sigmaX)), 0, rowSize - 1);
    int sLast = clamp(int(ceil (centerSample + 3.0f * sigmaX)), 0, rowSize - 1);

    float sampleWeightSum = 0.0f;
    for (int s = sFirst; s <= sLast; s++) {
        float dx = (float(s) + 0.5f) - centerSample;
        sampleWeightSum += exp(-0.5f * dx * dx / (sigmaX * sigmaX));
    }

    float centerRow = (float(size.y - pixel.y) - 0.5f) * rowsPerPixel;

    float sigmaY = max(0.7f, rowsPerPixel * 0.5f);
    int rFirst = clamp(int(floor(centerRow - 3.0f * sigmaY)), 0, rows - 1);
    int rLast = clamp(int(ceil (centerRow + 3.0f * sigmaY)), 0, rows - 1);

    float weightedSum = 0.0f;
    float weightSum = 0.0f;

    for (int r = rFirst; r <= rLast; r++) {
        float dy = (float(r) + 0.5f) - centerRow;
        float wy = exp(-0.5f * dy * dy / (sigmaY * sigmaY));

        int rowOffset = r * rowSize;
        float rowSum = 0.0f;
        for (int s = sFirst; s <= sLast; s++) {
            float dx = (float(s) + 0.5f) - centerSample;
            float wx = exp(-0.5f * dx * dx / (sigmaX * sigmaX));
            rowSum += samples[rowOffset + s] * wx;
        }

        weightedSum += (rowSum / sampleWeightSum) * wy;
        weightSum += wy;
    }

    float avgVal = weightedSum / weightSum;
    float normVal = clamp(1.0f - (maxVal - avgVal) / valueRange, 0.0f, 1.0f);

    float mapIdx = normVal * float(colorMapSize - 1);
    int mapIdxLo = clamp(int(mapIdx), 0, colorMapSize - 1);
    int mapIdxHi = clamp(int(ceil(mapIdx)), 0, colorMapSize - 1);
    float mapIdxFractional = mapIdx - floor(mapIdx);

    color[0] = float(colors[mapIdxLo] >> 24) / 255.0f * (1.0f - mapIdxFractional) + float(colors[mapIdxHi] >> 24) / 255.0f * mapIdxFractional;
    color[1] = float((colors[mapIdxLo] >> 16) & 0xffu) / 255.0f * (1.0f - mapIdxFractional) + float((colors[mapIdxHi] >> 16) & 0xffu) / 255.0f * mapIdxFractional;
    color[2] = float((colors[mapIdxLo] >> 8) & 0xffu) / 255.0f * (1.0f - mapIdxFractional) + float((colors[mapIdxHi] >> 8) & 0xffu) / 255.0f * mapIdxFractional;

    imageStore(outputTexture, pixel, color);
}