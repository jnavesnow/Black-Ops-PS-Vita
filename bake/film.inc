// The film matrices of the original, taken as they are from engine/src/universal/com_math.cpp.
#include <math.h>
#include <string.h>
#define __cdecl
#define Assert_MyHandler(...) 1
#define __debugbreak()
static float sRGBtoXYZ[4][4] =
{
  { 0.41240001, 0.21259999, 0.019300001, 0.0 },
  { 0.3576, 0.71520001, 0.1192, 0.0 },
  { 0.1805, 0.0722, 0.95050001, 0.0 },
  { 0.0, 0.0, 0.0, 1.0 }
};
static float XYZtosRGB[4][4] =
{
  { 3.24071, -0.96925801, 0.055635199, 0.0 },
  { -1.5372601, 1.87599, -0.203996, 0.0 },
  { -0.49857101, 0.041555699, 1.05707, 0.0 },
  { 0.0, 0.0, 0.0, 1.0 }
};
static float bradfordMA[4][4] =
{
  { 0.8951, -0.75019997, 0.038899999, 0.0 },
  { 0.26640001, 1.7135, -0.068499997, 0.0 },
  { -0.16140001, 0.036699999, 1.0296, 0.0 },
  { 0.0, 0.0, 0.0, 1.0 }
};
static float bradfordMI[4][4] =
{
  { 0.98699301, 0.43230501, -0.008529, 0.0 },
  { -0.147054, 0.51836002, 0.040043, 0.0 },
  { 0.159963, 0.049291, 0.96848702, 0.0 },
  { 0.0, 0.0, 0.0, 1.0 }
};
static void __cdecl MatrixTransformVector44(const float *vec, const float (*mat)[4], float *out)
{
    if ( vec == out
        && !Assert_MyHandler("C:\\projects_pc\\cod\\codsrc\\src\\universal\\com_math.cpp", 1742, 0, "%s", "vec != out") )
    {
        __debugbreak();
    }
    *out = (float)((float)((float)(*vec * (*mat)[0]) + (float)(vec[1] * (float)(*mat)[4]))
                             + (float)(vec[2] * (float)(*mat)[8]))
             + (float)(vec[3] * (float)(*mat)[12]);
    out[1] = (float)((float)((float)(*vec * (float)(*mat)[1]) + (float)(vec[1] * (float)(*mat)[5]))
                                 + (float)(vec[2] * (float)(*mat)[9]))
                 + (float)(vec[3] * (float)(*mat)[13]);
    out[2] = (float)((float)((float)(*vec * (float)(*mat)[2]) + (float)(vec[1] * (float)(*mat)[6]))
                                 + (float)(vec[2] * (float)(*mat)[10]))
                 + (float)(vec[3] * (float)(*mat)[14]);
    out[3] = (float)((float)((float)(*vec * (float)(*mat)[3]) + (float)(vec[1] * (float)(*mat)[7]))
                                 + (float)(vec[2] * (float)(*mat)[11]))
                 + (float)(vec[3] * (float)(*mat)[15]);
}
static void __cdecl MatrixMultiply44(const float (*in1)[4], const float (*in2)[4], float (*out)[4])
{
    if ( in1 == out
        && !Assert_MyHandler("C:\\projects_pc\\cod\\codsrc\\src\\universal\\com_math.cpp", 1488, 0, "%s", "in1 != out") )
    {
        __debugbreak();
    }
    if ( in2 == out
        && !Assert_MyHandler("C:\\projects_pc\\cod\\codsrc\\src\\universal\\com_math.cpp", 1489, 0, "%s", "in2 != out") )
    {
        __debugbreak();
    }
    (*out)[0] = (float)((float)((float)((*in1)[0] * (*in2)[0]) + (float)((float)(*in1)[1] * (float)(*in2)[4]))
                                        + (float)((float)(*in1)[2] * (float)(*in2)[8]))
                        + (float)((float)(*in1)[3] * (float)(*in2)[12]);
    (*out)[1] = (float)((float)((float)((*in1)[0] * (float)(*in2)[1]) + (float)((float)(*in1)[1] * (float)(*in2)[5]))
                                        + (float)((float)(*in1)[2] * (float)(*in2)[9]))
                        + (float)((float)(*in1)[3] * (float)(*in2)[13]);
    (*out)[2] = (float)((float)((float)((*in1)[0] * (float)(*in2)[2]) + (float)((float)(*in1)[1] * (float)(*in2)[6]))
                                        + (float)((float)(*in1)[2] * (float)(*in2)[10]))
                        + (float)((float)(*in1)[3] * (float)(*in2)[14]);
    (*out)[3] = (float)((float)((float)((*in1)[0] * (float)(*in2)[3]) + (float)((float)(*in1)[1] * (float)(*in2)[7]))
                                        + (float)((float)(*in1)[2] * (float)(*in2)[11]))
                        + (float)((float)(*in1)[3] * (float)(*in2)[15]);
    (*out)[4] = (float)((float)((float)((float)(*in1)[4] * (*in2)[0]) + (float)((float)(*in1)[5] * (float)(*in2)[4]))
                                        + (float)((float)(*in1)[6] * (float)(*in2)[8]))
                        + (float)((float)(*in1)[7] * (float)(*in2)[12]);
    (*out)[5] = (float)((float)((float)((float)(*in1)[4] * (float)(*in2)[1]) + (float)((float)(*in1)[5] * (float)(*in2)[5]))
                                        + (float)((float)(*in1)[6] * (float)(*in2)[9]))
                        + (float)((float)(*in1)[7] * (float)(*in2)[13]);
    (*out)[6] = (float)((float)((float)((float)(*in1)[4] * (float)(*in2)[2]) + (float)((float)(*in1)[5] * (float)(*in2)[6]))
                                        + (float)((float)(*in1)[6] * (float)(*in2)[10]))
                        + (float)((float)(*in1)[7] * (float)(*in2)[14]);
    (*out)[7] = (float)((float)((float)((float)(*in1)[4] * (float)(*in2)[3]) + (float)((float)(*in1)[5] * (float)(*in2)[7]))
                                        + (float)((float)(*in1)[6] * (float)(*in2)[11]))
                        + (float)((float)(*in1)[7] * (float)(*in2)[15]);
    (*out)[8] = (float)((float)((float)((float)(*in1)[8] * (*in2)[0]) + (float)((float)(*in1)[9] * (float)(*in2)[4]))
                                        + (float)((float)(*in1)[10] * (float)(*in2)[8]))
                        + (float)((float)(*in1)[11] * (float)(*in2)[12]);
    (*out)[9] = (float)((float)((float)((float)(*in1)[8] * (float)(*in2)[1]) + (float)((float)(*in1)[9] * (float)(*in2)[5]))
                                        + (float)((float)(*in1)[10] * (float)(*in2)[9]))
                        + (float)((float)(*in1)[11] * (float)(*in2)[13]);
    (*out)[10] = (float)((float)((float)((float)(*in1)[8] * (float)(*in2)[2])
                                                         + (float)((float)(*in1)[9] * (float)(*in2)[6]))
                                         + (float)((float)(*in1)[10] * (float)(*in2)[10]))
                         + (float)((float)(*in1)[11] * (float)(*in2)[14]);
    (*out)[11] = (float)((float)((float)((float)(*in1)[8] * (float)(*in2)[3])
                                                         + (float)((float)(*in1)[9] * (float)(*in2)[7]))
                                         + (float)((float)(*in1)[10] * (float)(*in2)[11]))
                         + (float)((float)(*in1)[11] * (float)(*in2)[15]);
    (*out)[12] = (float)((float)((float)((float)(*in1)[12] * (*in2)[0]) + (float)((float)(*in1)[13] * (float)(*in2)[4]))
                                         + (float)((float)(*in1)[14] * (float)(*in2)[8]))
                         + (float)((float)(*in1)[15] * (float)(*in2)[12]);
    (*out)[13] = (float)((float)((float)((float)(*in1)[12] * (float)(*in2)[1])
                                                         + (float)((float)(*in1)[13] * (float)(*in2)[5]))
                                         + (float)((float)(*in1)[14] * (float)(*in2)[9]))
                         + (float)((float)(*in1)[15] * (float)(*in2)[13]);
    (*out)[14] = (float)((float)((float)((float)(*in1)[12] * (float)(*in2)[2])
                                                         + (float)((float)(*in1)[13] * (float)(*in2)[6]))
                                         + (float)((float)(*in1)[14] * (float)(*in2)[10]))
                         + (float)((float)(*in1)[15] * (float)(*in2)[14]);
    (*out)[15] = (float)((float)((float)((float)(*in1)[12] * (float)(*in2)[3])
                                                         + (float)((float)(*in1)[13] * (float)(*in2)[7]))
                                         + (float)((float)(*in1)[14] * (float)(*in2)[11]))
                         + (float)((float)(*in1)[15] * (float)(*in2)[15]);
}
static void __cdecl colorTempToXYZ(float colorTemp, float *XYZ)
{
    float v2; // xmm0_4
    float v3; // xmm0_4
    double v4; // [esp+0h] [ebp-50h]
    double v5; // [esp+8h] [ebp-48h]
    double yd; // [esp+18h] [ebp-38h]
    double xd; // [esp+20h] [ebp-30h]
    double t3; // [esp+28h] [ebp-28h]
    double t2; // [esp+30h] [ebp-20h]
    double xd2; // [esp+38h] [ebp-18h]
    double xd3; // [esp+40h] [ebp-10h]
    float x; // [esp+48h] [ebp-8h]

    if ( colorTemp >= 1650.0 )
        v5 = colorTemp;
    else
        v5 = 1650.0;
    if ( v5 <= 25000.0 )
        v4 = v5;
    else
        v4 = 25000.0;
    t2 = v4 * v4;
    t3 = v4 * v4 * v4;
    if ( v4 >= 4000.0 )
    {
        if ( v4 >= 7000.0 )
            xd = -2006400000.0 / t3 + 1901800.0 / t2 + 247.48 / v4 + 0.23704;
        else
            xd = -4607000000.0 / t3 + 2967800.0 / t2 + 99.11 / v4 + 0.244063;
    }
    else
    {
        xd = -266123900.0 / t3 - 234358.0 / t2 + 877.6956 / v4 + 0.17991;
    }
    xd2 = xd * xd;
    xd3 = xd * xd * xd;
    if ( v4 >= 4000.0 )
    {
        yd = -3.0 * xd2 + 2.87 * xd - 0.275;
    }
    else if ( xd > 0.50338 || v4 <= 2222.0 )
    {
        yd = -1.1063814 * xd3 - 1.3481102 * xd2 + 2.18555832 * xd - 0.20219683;
    }
    else
    {
        yd = -0.9549476 * xd3 - 1.37418593 * xd2 + 2.09137015 * xd - 0.16748867;
    }
    v2 = xd;
    x = v2;
    v3 = yd;
    *XYZ = x;
    XYZ[1] = v3;
    XYZ[2] = (float)(1.0 - x) - v3;
    XYZ[3] = 1.0f;
}
static void __cdecl colorTempMatrix(float (*finalMatrix)[4], float colorTemp)
{
    float v2; // [esp+2E8h] [ebp-148h]
    float v3; // [esp+2F0h] [ebp-140h]
    float v4; // [esp+2F8h] [ebp-138h]
    float v5; // [esp+300h] [ebp-130h]
    float v6; // [esp+308h] [ebp-128h]
    float v7; // [esp+310h] [ebp-120h]
    float v8; // [esp+318h] [ebp-118h]
    float v9; // [esp+320h] [ebp-110h]
    float v10; // [esp+328h] [ebp-108h]
    float v11[16]; // [esp+330h] [ebp-100h] BYREF
    float in1[32]; // [esp+370h] [ebp-C0h] BYREF
    float v13[4]; // [esp+3F0h] [ebp-40h] BYREF
    float out[4]; // [esp+400h] [ebp-30h] BYREF
    float vec[4]; // [esp+410h] [ebp-20h] BYREF
    float XYZ[4]; // [esp+420h] [ebp-10h] BYREF

    colorTempToXYZ(6500.0, XYZ);
    colorTempToXYZ(colorTemp, vec);
    MatrixTransformVector44(XYZ, bradfordMA, out);
    MatrixTransformVector44(vec, bradfordMA, v13);
    in1[16] = v13[0] / out[0];
    memset(&in1[17], 0, 16);
    in1[21] = v13[1] / out[1];
    memset(&in1[22], 0, 16);
    in1[26] = v13[2] / out[2];
    memset(&in1[27], 0, 16);
    in1[31] = 1.0f;
    MatrixMultiply44(bradfordMA, (const float (*)[4])&in1[16], (float (*)[4])in1);
    MatrixMultiply44((const float (*)[4])in1, bradfordMI, (float (*)[4])v11);
    MatrixMultiply44(sRGBtoXYZ, (const float (*)[4])v11, (float (*)[4])in1);
    MatrixMultiply44((const float (*)[4])in1, XYZtosRGB, finalMatrix);
    (*finalMatrix)[0] = (*finalMatrix)[0] + 0.00048828125;
    v10 = floor((float)((*finalMatrix)[0] * 1024.0));
    (*finalMatrix)[0] = v10 / 1024.0;
    (*finalMatrix)[1] = (*finalMatrix)[1] + 0.00048828125;
    v9 = floor((float)((*finalMatrix)[1] * 1024.0));
    (*finalMatrix)[1] = v9 / 1024.0;
    (*finalMatrix)[2] = (*finalMatrix)[2] + 0.00048828125;
    v8 = floor((float)((*finalMatrix)[2] * 1024.0));
    (*finalMatrix)[2] = v8 / 1024.0;
    (*finalMatrix)[4] = (*finalMatrix)[4] + 0.00048828125;
    v7 = floor((float)((*finalMatrix)[4] * 1024.0));
    (*finalMatrix)[4] = v7 / 1024.0;
    (*finalMatrix)[5] = (*finalMatrix)[5] + 0.00048828125;
    v6 = floor((float)((*finalMatrix)[5] * 1024.0));
    (*finalMatrix)[5] = v6 / 1024.0;
    (*finalMatrix)[6] = (*finalMatrix)[6] + 0.00048828125;
    v5 = floor((float)((*finalMatrix)[6] * 1024.0));
    (*finalMatrix)[6] = v5 / 1024.0;
    (*finalMatrix)[8] = (*finalMatrix)[8] + 0.00048828125;
    v4 = floor((float)((*finalMatrix)[8] * 1024.0));
    (*finalMatrix)[8] = v4 / 1024.0;
    (*finalMatrix)[9] = (*finalMatrix)[9] + 0.00048828125;
    v3 = floor((float)((*finalMatrix)[9] * 1024.0));
    (*finalMatrix)[9] = v3 / 1024.0;
    (*finalMatrix)[10] = (*finalMatrix)[10] + 0.00048828125;
    v2 = floor((float)((*finalMatrix)[10] * 1024.0));
    (*finalMatrix)[10] = v2 / 1024.0;
}
static void colorHueMatrix(float finalMatrix[4][4], float hue)
{
    float rot[4][4];
    float basis1[4][4];
    float basis2[4][4];
    float tmp[4][4];

    const float H = hue * (3.14159265358979323846f / 180.0f);
    const float s = sinf(H);
    const float c = cosf(H);

    memset(basis1, 0, sizeof(basis1));

    basis1[0][0] = 0.81649655f;   // R
    basis1[0][1] = 0.0f;          // G
    basis1[0][2] = 0.53451085f;   // B

    basis1[1][0] = -0.40824828f;
    basis1[1][1] = 0.70710665f;
    basis1[1][2] = 1.0555116f;

    basis1[2][0] = -0.40824828f;
    basis1[2][1] = -0.70710677f;
    basis1[2][2] = 0.14204822f;

    basis1[3][3] = 1.0f;

    memset(rot, 0, sizeof(rot));

    rot[0][0] = 1.0f;  // luma unaffected
    rot[1][1] = c;
    rot[1][2] = -s;
    rot[2][1] = s;
    rot[2][2] = c;
    rot[3][3] = 1.0f;

    memset(basis2, 0, sizeof(basis2));

    basis2[0][0] = 0.84678853f;
    basis2[0][1] = -0.37795621f;
    basis2[0][2] = -0.37795624f;

    basis2[1][0] = -0.37292805f;
    basis2[1][1] = 0.33417869f;
    basis2[1][2] = -1.0800347f;

    basis2[2][0] = 0.5773502f;
    basis2[2][1] = 0.5773502f;
    basis2[2][2] = 0.5773502f;

    basis2[3][3] = 1.0f;

    MatrixMultiply44(basis1, rot, tmp);

    MatrixMultiply44(tmp, basis2, finalMatrix);

    for (int r = 0; r < 3; r++)
    {
        for (int c2 = 0; c2 < 3; c2++)
        {
            float v = finalMatrix[r][c2] + 0.00048828125f; // +1/2048
            v = floorf(v * 1024.0f) * (1.0f / 1024.0f);
            finalMatrix[r][c2] = v;
        }
    }
}
static void __cdecl colorSaturationMatrix(float (*finalMatrix)[4], float saturation)
{
    float r; // [esp+0h] [ebp-Ch]
    float g; // [esp+4h] [ebp-8h]

    r = (float)(1.0 - saturation) * 0.25;
    g = (float)(1.0 - saturation) * 0.5;
    (*finalMatrix)[0] = r + saturation;
    (*finalMatrix)[1] = r;
    (*finalMatrix)[2] = r;
    (*finalMatrix)[3] = 0.0f;
    (*finalMatrix)[4] = g;
    (*finalMatrix)[5] = g + saturation;
    (*finalMatrix)[6] = g;
    (*finalMatrix)[7] = 0.0f;
    (*finalMatrix)[8] = r;
    (*finalMatrix)[9] = r;
    (*finalMatrix)[10] = r + saturation;
    (*finalMatrix)[15] = 0.0f;
    (*finalMatrix)[12] = 0.0f;
    (*finalMatrix)[13] = 0.0f;
    (*finalMatrix)[14] = 0.0f;
    (*finalMatrix)[15] = 1.0f;
}
