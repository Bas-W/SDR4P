#version 310 es

// @TODO: add configurable segments (# bars, freq range per bar)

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

    float samplesPerPixel = float(rowSize) / float(size.x);
    float rowsPerPixel = float(rows) / float(size.y);

    float centerRowF = 0.0f;
    int startRow = 0, endRow = 0;
    int startSample = 0, endSample = 0;

    float totalVal = 0.0f;
    int n = 0;

    if (rowsPerPixel > 1.0f) {
        centerRowF = (float(size.y - pixel.y - 1) + 0.5) * rowsPerPixel;
        float startRowF = centerRowF - rowsPerPixel * 0.5;
        float endRowF = centerRowF + rowsPerPixel * 0.5;

        startRow = clamp(int(floor(startRowF)), 0, rows - 1);
        endRow = clamp(int(ceil(endRowF)), 0, rows - 1);
    } else {
        centerRowF = float(size.y - pixel.y - 1) * rowsPerPixel;

        startRow = clamp(int(floor(centerRowF)), 0, rows - 1);
        endRow = clamp(int(ceil(centerRowF)), 0, rows - 1);
    }

    if (samplesPerPixel > 1.0f) {
        float centerSampleF = (float(pixel.x) + 0.5) * samplesPerPixel;
        float startSampleF = centerSampleF - samplesPerPixel * 0.5;
        float endSampleF = centerSampleF + samplesPerPixel * 0.5;

        startSample = clamp(int(floor(startSampleF)), 0, rowSize - 1);
        endSample = clamp(int(ceil(endSampleF)), 0, rowSize - 1);
    } else {
        float sampleF = float(pixel.x) * samplesPerPixel;

        startSample = int(sampleF);
        endSample = int(sampleF);
    }

    for (int i = startRow; i <= endRow; i++) {
        int rowOffset = i * rowSize;

        int startSampleIdx = startSample + rowOffset;
        int endSampleIdx = endSample + rowOffset;

        for (int j = startSampleIdx; j <= endSampleIdx; j++) {
            totalVal += samples[j];
            n++;
        }
    }

    float normVal = clamp(1.0f - (maxVal - totalVal / float(n)) / valueRange, 0.0f, 1.0f);

    float mapIdx = normVal * float(colorMapSize - 1);
    int mapIdxLo = clamp(int(mapIdx), 0, colorMapSize - 1);
    int mapIdxHi = clamp(int(ceil(mapIdx)), 0 , colorMapSize - 1);
    float mapIdxFractional = mapIdx - floor(mapIdx);

    color[0] = float(colors[mapIdxLo] >> 24) / 255.0f * (1.0f - mapIdxFractional) + float(colors[mapIdxHi] >> 24) / 255.0f * mapIdxFractional;
    color[1] = float((colors[mapIdxLo] >> 16) & 0xffu) / 255.0f * (1.0f - mapIdxFractional) + float((colors[mapIdxHi] >> 16) & 0xffu) / 255.0f * mapIdxFractional;
    color[2] = float((colors[mapIdxLo] >> 8) & 0xffu) / 255.0f * (1.0f - mapIdxFractional) + float((colors[mapIdxHi] >> 8) & 0xffu) / 255.0f * mapIdxFractional;

    imageStore(outputTexture, pixel, color);
}