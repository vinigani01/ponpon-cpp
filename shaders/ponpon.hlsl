cbuffer PonponUniforms : register(b0) {
  // Slot 0
  float2 uResolution;
  float uTime;
  int uQuality; // 0 = eco, 1 = balanced, 2 = high

  // Slot 1
  float uOrbitMode;
  float uCamYaw;
  float uCamPitch;
  float uCamDist;

  // Slot 2
  float2 uPetScreenPos;
  float uPetScalePx;
  float uPetYaw;

  // Slot 3
  float uPetTilt;
  float uPetPitch;
  float uVisible;
  float uUpright;

  // Slot 4
  float uSleepCurl;
  float uDangle;
  float uSquash;
  float uCheekPuff;

  // Slot 5
  float3 uRumpPos;
  float uEarTwitchL;

  // Slot 6
  float3 uRumpRad;
  float uEarTwitchR;

  // Slot 7
  float3 uMidPos;
  float uEyeClose;

  // Slot 8
  float3 uMidRad;
  float uEyeOpen;

  // Slot 9
  float3 uChestPos;
  float uHappyEyes;

  // Slot 10
  float3 uChestRad;
  float uSniffBob;

  // Slot 11
  float3 uBellyPos;
  float uChewPhase;

  // Slot 12
  float3 uBellyRad;
  float uBreathPhase;

  // Slot 13
  float3 uHeadPos;
  float uPawInward;

  // Slot 14
  float3 uHeadRot;
  float uHeldSeedAmount;

  // Slot 15
  float3 uTorsoRot;
  float uHeldSeedSpin;

  // Slot 16
  float2 uNeckRot;
  float2 uEyeGaze;

  // Slot 17
  float3 uShoulderL;
  float uHeldSeedTilt;

  // Slot 18
  float3 uShoulderR;
  float uSeedBite;

  // Slot 19
  float3 uElbowL;
  float uMouthOpen;

  // Slot 20
  float3 uElbowR;
  float uHouseScalePx;

  // Slot 21
  float3 uPawFL;
  float uHouseBounce;

  // Slot 22
  float3 uPawFR;
  float uHouseVisible;

  // Slot 23
  float3 uHipL;
  float uSeedScalePx;

  // Slot 24
  float3 uHipR;
  float uSeedRot;

  // Slot 25
  float3 uPawBL;
  float uSeedVisible;

  // Slot 26
  float3 uPawBR;
  float uSeedInFront;

  // Slot 27
  float3 uTailPos;
  float uBallScalePx;

  // Slot 28
  float3 uTailDir;
  float uBallRotY;

  // Slot 29
  float3 uHeldSeedPos;
  float uBallShadowAlpha;

  // Slot 30
  float2 uHouseScreenPos;
  float2 uSeedScreenPos;

  // Slot 31
  float2 uBallScreenPos;
  float2 uBallRot;

  // Slot 32
  float3 uBallSquash;
  float uBallVisible;

  // Slot 33
  float2 uBallShadowPos;
  float2 uBallShadowRad;

  // Slot 34
  float uBallInFront;
  float uDrawerScalePx;
  float2 uDrawerScreenPos;

  // Slot 35
  float uDrawerVisible;
  float uDrawerOpacity;
  float uDrawerOpen;
  float uDrawerHover;

  // Slot 36
  float uDrawerBounce;
  float uDrawerTilt;
  float uDrawerFacing;
  float uDrawerFiles;

  // Slot 37
  float uDrawerPaperPop;
  float3 _padTail;
};

struct VSOut {
  float4 pos : SV_Position;
  float2 uv : TEXCOORD0;
};

VSOut VSMain(uint vertexId : SV_VertexID) {
  VSOut o;
  // Clockwise fullscreen triangle covering [-1, 1] x [-1, 1]
  float2 ndc = float2(
    (vertexId == 2) ? 3.0 : -1.0,
    (vertexId == 1) ? 3.0 : -1.0
  );
  o.pos = float4(ndc, 0.0, 1.0);
  o.uv = ndc * 0.5 + 0.5;
  return o;
}

// Material IDs
static const float MAT_FUR_BODY = 1.0;
static const float MAT_FUR_HEAD = 2.0;
static const float MAT_EAR_OUTER = 3.0;
static const float MAT_EAR_INNER = 4.0;
static const float MAT_EYE = 5.0;
static const float MAT_NOSE = 6.0;
static const float MAT_PAW = 7.0;
static const float MAT_SEED = 8.0;
static const float MAT_HOUSE = 9.0;
static const float MAT_HOUSE_DARK = 10.0;
static const float MAT_BALL = 11.0;
static const float MAT_EYELID = 12.0;
static const float MAT_TAIL = 13.0;
static const float MAT_DRAWER_BODY = 14.0;
static const float MAT_DRAWER_FRONT = 15.0;
static const float MAT_DRAWER_CAVITY = 16.0;
static const float MAT_DRAWER_HANDLE = 17.0;
static const float MAT_DRAWER_PAPER = 18.0;

// --- Rotation & SDF Primitives ---

float glslMod(float x, float y) {
  return x - y * floor(x / y);
}

// Exact match to GLSL column-major mat2(c, -s, s, c) * p
float2 rot2Mul(float a, float2 p) {
  float c = cos(a);
  float s = sin(a);
  return float2(c * p.x + s * p.y, -s * p.x + c * p.y);
}

float3 rotateYXZ(float3 p, float yaw, float pitch, float roll) {
  p.xy = rot2Mul(-roll, p.xy);
  p.yz = rot2Mul(-pitch, p.yz);
  p.xz = rot2Mul(-yaw, p.xz);
  return p;
}

float3 applyRotYXZForward(float3 p, float yaw, float pitch, float roll) {
  p.xz = rot2Mul(yaw, p.xz);
  p.yz = rot2Mul(pitch, p.yz);
  p.xy = rot2Mul(roll, p.xy);
  return p;
}

float3 rotatePointAround(float3 pt, float3 pivot, float yaw, float pitch, float roll) {
  return pivot + applyRotYXZForward(pt - pivot, yaw, pitch, roll);
}

float smin(float a, float b, float k) {
  float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
  return lerp(b, a, h) - k * h * (1.0 - h);
}

float smax(float a, float b, float k) {
  return -smin(-a, -b, k);
}

float sdEllipsoid(float3 p, float3 r) {
  float k0 = length(p / r);
  float k1 = length(p / (r * r));
  return k0 * (k0 - 1.0) / max(k1, 1e-5);
}

float sdCapsule(float3 p, float3 a, float3 b, float ra, float rb) {
  float3 ba = b - a;
  float3 pa = p - a;
  float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
  return length(pa - ba * h) - lerp(ra, rb, h);
}

float sdSplayedDigits(float3 qp, float spreadOuter, float baseZ, float tipZ, float tipY, float baseR, float tipR) {
  float3 qs = float3(abs(qp.x), qp.y, qp.z);
  float xIn = spreadOuter * 0.3333;
  float dInner = sdCapsule(
    qs,
    float3(xIn * 0.68, 0.001, baseZ),
    float3(xIn * 1.12, tipY, baseZ + (tipZ - baseZ) * 0.9467),
    baseR,
    tipR
  );
  float dOuter = sdCapsule(
    qs,
    float3(spreadOuter * 0.68, 0.001, baseZ),
    float3(spreadOuter * 1.12, tipY, baseZ + (tipZ - baseZ) * 0.84),
    baseR,
    tipR
  );
  return min(dInner, dOuter);
}

float sdRoundBox(float3 p, float3 b, float r) {
  float3 q = abs(p) - b;
  return length(max(q, float3(0.0, 0.0, 0.0))) + min(max(q.x, max(q.y, q.z)), 0.0) - r;
}

float sdCylinderY(float3 p, float r, float h) {
  float2 d = abs(float2(length(p.xz), p.y)) - float2(r, h);
  return min(max(d.x, d.y), 0.0) + length(max(d, float2(0.0, 0.0)));
}

float hash31(float3 p) {
  p = frac(p * 0.1031);
  p += dot(p, p.yzx + 33.33);
  return frac((p.x + p.y) * p.z);
}

float noise3(float3 p) {
  float3 i = floor(p);
  float3 f = frac(p);
  f = f * f * (3.0 - 2.0 * f);
  return lerp(
    lerp(lerp(hash31(i), hash31(i + float3(1.0, 0.0, 0.0)), f.x),
         lerp(hash31(i + float3(0.0, 1.0, 0.0)), hash31(i + float3(1.0, 1.0, 0.0)), f.x), f.y),
    lerp(lerp(hash31(i + float3(0.0, 0.0, 1.0)), hash31(i + float3(1.0, 0.0, 1.0)), f.x),
         lerp(hash31(i + float3(0.0, 1.0, 1.0)), hash31(i + float3(1.0, 1.0, 1.0)), f.x), f.y),
    f.z
  );
}

// --- Transform World Point to Hamster Local Space ---

float3 toHamsterLocal(float3 wp) {
  float3 p = wp;
  p.xz = rot2Mul(-uPetYaw, p.xz);
  float3 pivot = lerp(float3(0.0, 0.28, 0.0), float3(0.0, 0.62, 0.0), uDangle);
  p -= pivot;
  p.xy = rot2Mul(-uPetTilt, p.xy);
  p.yz = rot2Mul(-uPetPitch, p.yz);
  p += pivot;

  float sy = clamp(1.0 - uSquash, 0.84, 1.18);
  float sxz = rsqrt(sy);
  p.y /= sy;
  p.xz /= sxz;
  return p;
}

// --- Hamster Signed Distance Field ---

float2 mapHamster(float3 wp, out float3 outBodyP, out float3 outHeadP) {
  float3 p = toHamsterLocal(wp);
  outBodyP = p;

  float breath = 1.0 + 0.018 * sin(uBreathPhase);
  float quadMask = clamp(1.0 - uUpright - uDangle, 0.0, 1.0);

  // 1. Core torso
  float3 rumpRad = uRumpRad;
  float3 midRad = uMidRad * float3(breath, 0.98 + 0.02 * breath, 1.0);
  float3 chestRad = uChestRad * float3(breath, 1.0, 1.0);

  float3 pRump = p - uRumpPos;
  float dRump = sdEllipsoid(pRump, rumpRad);

  if (quadMask > 0.01) {
    float3 qButt = float3(abs(p.x), p.y, p.z);
    float dButtCheeks = sdEllipsoid(
      qButt - float3(0.088, uRumpPos.y - 0.044, uRumpPos.z - 0.045),
      float3(0.146, 0.134, 0.156)
    );
    float dButtRump = smin(dRump, dButtCheeks, 0.048);
    float dButtCleft = sdCapsule(
      p,
      float3(0.0, 0.032, uTailPos.z + 0.025),
      float3(0.0, uTailPos.y - 0.016, uTailPos.z + 0.004),
      0.011,
      0.013
    );
    dButtRump = smax(dButtRump, -dButtCleft, 0.022);
    dRump = lerp(dRump, dButtRump, quadMask);
  }

  float torsoScale = clamp(1.0 - uSleepCurl, 0.0, 1.0);
  float3 torsoRot = uTorsoRot * torsoScale;
  float2 neckRot = uNeckRot * torsoScale;
  float3 upperPivot = lerp(float3(0.0, 0.18, -0.04), float3(0.0, 0.24, 0.0), uUpright);
  float frontArmTorsoW = clamp((uUpright - 0.35) / 0.45, 0.0, 1.0);

  float3 midAnchor = rotatePointAround(uMidPos, upperPivot, torsoRot.y * 0.42, torsoRot.x * 0.42, torsoRot.z * 0.42);
  float3 pMid = rotateYXZ(p - midAnchor, torsoRot.y * 0.42, torsoRot.x * 0.42, torsoRot.z * 0.42);
  float dMid = sdEllipsoid(pMid, midRad);

  float3 chestAnchor = rotatePointAround(uChestPos, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 pChest = rotateYXZ(p - chestAnchor, torsoRot.y, torsoRot.x, torsoRot.z);
  float dChest = sdEllipsoid(pChest, chestRad);

  float3 pBelly = p - uBellyPos;
  float dBelly = sdEllipsoid(pBelly, uBellyRad * float3(breath, 1.0, 1.0));

  float dTorso = smin(dRump, dMid, 0.105);
  dTorso = smin(dTorso, dChest, 0.098);
  dTorso = smin(dTorso, dBelly, 0.088);

  if (quadMask > 0.01) {
    float floorCut = -(p.y - 0.020) * 0.65;
    float dQuadTorso = smax(dTorso, floorCut, 0.024);
    dTorso = lerp(dTorso, dQuadTorso, quadMask);
  }

  // 2. Neck & Head
  float3 neckBase = chestAnchor + applyRotYXZForward(float3(0.0, 0.030, 0.014), torsoRot.y, torsoRot.x, torsoRot.z);
  float3 headTorsoPos = rotatePointAround(uHeadPos, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 headEffPos = rotatePointAround(headTorsoPos, neckBase, neckRot.y, neckRot.x, 0.0);
  float3 headTotalRot = float3(
    torsoRot.x + neckRot.x + uHeadRot.x,
    torsoRot.y + neckRot.y + uHeadRot.y,
    torsoRot.z + uHeadRot.z
  );

  float3 qh = rotateYXZ(p - headEffPos, headTotalRot.y, headTotalRot.x, headTotalRot.z);
  outHeadP = qh;

  float dCranium = sdEllipsoid(
    qh - float3(0.0, 0.015 - 0.004 * quadMask, -0.025),
    float3(0.172 - 0.006 * quadMask, 0.156 - 0.012 * quadMask, 0.178 - 0.006 * quadMask)
  );

  float3 headNeckEnd = headEffPos + applyRotYXZForward(float3(0.0, -0.018, -0.018), headTotalRot.y, headTotalRot.x, headTotalRot.z);
  float dNeck = sdCapsule(p, neckBase, headNeckEnd, lerp(0.168, 0.148, quadMask), lerp(0.154, 0.136, quadMask));
  dTorso = smin(dTorso, dNeck, 0.078);

  float3 qCheek = float3(abs(qh.x), qh.y, qh.z);
  float puff = 1.0 + 0.28 * uCheekPuff;
  float chewWobble = 0.008 * sin(uChewPhase * 2.0) * uCheekPuff;
  float3 cheekCenter = float3(0.126 + 0.015 * uCheekPuff, -0.048 - 0.012 * quadMask + chewWobble, 0.036);
  float3 cheekRad = float3(0.102 * puff, (0.090 + 0.010 * quadMask) * (1.0 + 0.16 * uCheekPuff), (0.108 + 0.008 * quadMask) * puff);
  float dCheeks = sdEllipsoid(qCheek - cheekCenter, cheekRad);

  float sniffY = 0.006 * uSniffBob;
  float chewJaw = 0.015 * clamp(uMouthOpen, 0.0, 1.0);
  float dMuzzle = sdEllipsoid(qh - float3(0.0, -0.034 + sniffY, 0.112), float3(0.088, 0.068, 0.088));

  float3 qPad = float3(abs(qh.x), qh.y - sniffY, qh.z);
  float dPads = sdEllipsoid(qPad - float3(0.033, -0.050 + chewJaw * 0.20, 0.162), float3(0.042, 0.034, 0.038));

  float dChin = sdEllipsoid(qh - float3(0.0, -0.082 + sniffY * 0.4 - chewJaw, 0.118 + chewJaw * 0.25), float3(0.058, 0.035, 0.062));

  float dHead = smin(dCranium, dCheeks, 0.054);
  dHead = smin(dHead, dMuzzle, 0.046);
  dHead = smin(dHead, dPads, 0.022);
  dHead = smin(dHead, dChin, 0.028);

  float3 eyeCenterL = float3(-0.085, 0.025, 0.112);
  float3 eyeCenterR = float3(0.085, 0.025, 0.112);
  float3 qEyeL = qh - eyeCenterL;
  float3 qEyeR = qh - eyeCenterR;
  float dHeadRaw = dHead;
  if (dHeadRaw < 0.065) {
    float dSockets = min(length(qEyeL), length(qEyeR)) - 0.039;
    dHead = smax(dHead, -dSockets, 0.012);

    float dPhiltrum = sdCapsule(
      qh,
      float3(0.0, -0.028 + sniffY, 0.194),
      float3(0.0, -0.058 + sniffY, 0.193),
      0.0028,
      0.0032
    );
    float dMouthCleft = sdCapsule(
      qh,
      float3(0.0, -0.060 + sniffY, 0.191),
      float3(0.0, -0.074 + sniffY - chewJaw * 0.65, 0.166),
      0.0055 + chewJaw * 0.22,
      0.006 + chewJaw * 0.28
    );
    float3 qMouthCorner = float3(abs(qh.x), qh.y - sniffY, qh.z);
    float dMouthW = sdCapsule(
      qMouthCorner,
      float3(0.004, -0.059, 0.190),
      float3(0.022, -0.052, 0.184),
      0.0028,
      0.0022
    );
    dHead = smax(dHead, -min(dMouthCleft, min(dPhiltrum, dMouthW)), 0.005);
  }

  float dBodyHead = smin(dTorso, dHead, 0.068);

  float matId = (dHead < dTorso + 0.015) ? MAT_FUR_HEAD : MAT_FUR_BODY;
  float d = dBodyHead;

  // 3. Ears
  float twitch = (qh.x < 0.0) ? uEarTwitchL : uEarTwitchR;
  float3 earOrigin = float3(0.125, 0.128 - 0.010 * quadMask, -0.020 - 0.012 * quadMask);
  float3 qe = float3(abs(qh.x), qh.y, qh.z) - earOrigin;
  qe.xz = rot2Mul(-0.24, qe.xz);
  qe.xy = rot2Mul(0.50 - 0.08 * quadMask + twitch, qe.xy);
  qe.yz = rot2Mul(-0.12 + 0.14 * quadMask + twitch * 0.45, qe.yz);

  float dEarOuter = sdEllipsoid(qe, float3(0.049, 0.062, 0.021));
  float dEarHollow = sdEllipsoid(qe - float3(0.0, 0.001, 0.0145), float3(0.034, 0.045, 0.015));
  float dEarCup = smax(dEarOuter, -dEarHollow, 0.0065);
  float dTragus = sdEllipsoid(qe - float3(-0.010, -0.024, 0.007), float3(0.014, 0.013, 0.010));
  dEarCup = smin(dEarCup, dTragus, 0.005);

  float dAttached = smin(d, dEarCup, 0.009);
  if (dEarCup < d + 0.0025) {
    matId = (qe.z > 0.0005 && length((qe.xy - float2(0.0, 0.001)) / float2(0.035, 0.046)) < 0.94)
      ? MAT_EAR_INNER
      : MAT_EAR_OUTER;
  }
  d = dAttached;

  // 4. Limbs & Paws
  float3 shoulderLEff = rotatePointAround(uShoulderL, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 shoulderREff = rotatePointAround(uShoulderR, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 elbowLEff = lerp(uElbowL, rotatePointAround(uElbowL, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
  float3 elbowREff = lerp(uElbowR, rotatePointAround(uElbowR, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
  float3 pawFLEff = lerp(uPawFL, rotatePointAround(uPawFL, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
  float3 pawFREff = lerp(uPawFR, rotatePointAround(uPawFR, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);

  float3 wristOff = float3(0.0, lerp(0.012, 0.007, quadMask), lerp(-0.006, -0.022, quadMask));
  float upperArmRad = lerp(0.056, 0.045, quadMask);
  float elbowRad = lerp(0.043, 0.032, quadMask);
  float wristRad = lerp(0.032, 0.022, quadMask);

  float dUpperL = sdCapsule(p, shoulderLEff, elbowLEff, upperArmRad, elbowRad);
  float dForeL = sdCapsule(p, elbowLEff, pawFLEff + wristOff, elbowRad, wristRad);
  float dFrontLimbL = smin(dUpperL, dForeL, 0.014);

  float dUpperR = sdCapsule(p, shoulderREff, elbowREff, upperArmRad, elbowRad);
  float dForeR = sdCapsule(p, elbowREff, pawFREff + wristOff, elbowRad, wristRad);
  float dFrontLimbR = smin(dUpperR, dForeR, 0.014);

  float dFrontArms = min(dFrontLimbL, dFrontLimbR);
  d = smin(d, dFrontArms, lerp(0.044, 0.026, quadMask));

  float pawInw = clamp(uPawInward, 0.0, 1.0);
  float3 frontPalmRad = float3(lerp(0.025, 0.021, quadMask), lerp(0.017, 0.013, quadMask), lerp(0.026, 0.028, quadMask));
  float3 qpFL = p - pawFLEff;
  float3 qpFR = p - pawFREff;
  if (pawInw > 0.01) {
    qpFL.xz = rot2Mul(-0.52 * pawInw, qpFL.xz);
    qpFL.yz = rot2Mul(0.28 * pawInw, qpFL.yz);
    qpFL.xy = rot2Mul(-0.26 * pawInw, qpFL.xy);
    qpFR.xz = rot2Mul(0.52 * pawInw, qpFR.xz);
    qpFR.yz = rot2Mul(0.28 * pawInw, qpFR.yz);
    qpFR.xy = rot2Mul(0.26 * pawInw, qpFR.xy);
  }

  float dPalmFL = sdEllipsoid(qpFL, frontPalmRad);
  float dPalmFR = sdEllipsoid(qpFR, frontPalmRad);

  float fSpreadOuter = lerp(0.016, 0.014, quadMask);
  float fBaseZ = lerp(0.012, 0.015, quadMask);
  float fTipZ = lerp(0.036, 0.043, quadMask);
  float fTipY = lerp(0.002 + 0.005 * pawInw, -0.002, quadMask);
  float fBaseR = lerp(0.0068, 0.0060, quadMask);
  float fTipR = lerp(0.0052, 0.0046, quadMask);

  bool useLeftF = dPalmFL < dPalmFR;
  float3 qpF = useLeftF ? qpFL : qpFR;
  float dPalmF = useLeftF ? dPalmFL : dPalmFR;
  float thumbSignF = useLeftF ? 1.0 : -1.0;
  float dFingersFL = dPalmF - 0.022;
  if (dPalmF < 0.042) {
    dFingersFL = min(
      sdSplayedDigits(qpF, fSpreadOuter, fBaseZ, fTipZ, fTipY, fBaseR, fTipR),
      sdCapsule(qpF, float3(thumbSignF * 0.015, 0.000, 0.006), float3(thumbSignF * 0.023, 0.002, 0.016), 0.0052, 0.0042)
    );
  }
  float dFrontPaws = smin(dPalmF, dFingersFL, 0.0042);
  if (dFrontPaws < d + 0.004) {
    matId = MAT_PAW;
  }
  d = smin(d, dFrontPaws, 0.012);

  float dHindThighL = sdCapsule(
    p,
    uHipL,
    uPawBL + float3(0.0, lerp(0.018, 0.010, quadMask), lerp(-0.014, -0.034, quadMask)),
    lerp(0.084, 0.068, quadMask),
    lerp(0.042, 0.024, quadMask)
  );
  float dHindThighR = sdCapsule(
    p,
    uHipR,
    uPawBR + float3(0.0, lerp(0.018, 0.010, quadMask), lerp(-0.014, -0.034, quadMask)),
    lerp(0.084, 0.068, quadMask),
    lerp(0.042, 0.024, quadMask)
  );
  float dHindThighs = min(dHindThighL, dHindThighR);
  d = smin(d, dHindThighs, lerp(0.050, 0.028, quadMask));

  float3 hindPalmRad = float3(lerp(0.029, 0.024, quadMask), lerp(0.017, 0.013, quadMask), lerp(0.033, 0.038, quadMask));
  float3 qpBL = p - uPawBL;
  float3 qpBR = p - uPawBR;
  float dPalmBL = sdEllipsoid(qpBL, hindPalmRad);
  float dPalmBR = sdEllipsoid(qpBR, hindPalmRad);

  float tSpreadOuter = lerp(0.020, 0.017, quadMask);
  float tBaseZ = lerp(0.020, 0.024, quadMask);
  float tTipZ = lerp(0.052, 0.060, quadMask);
  float tBaseR = lerp(0.0076, 0.0068, quadMask);
  float tTipR = lerp(0.0058, 0.0052, quadMask);

  bool useLeftB = dPalmBL < dPalmBR;
  float3 qpB = useLeftB ? qpBL : qpBR;
  float dPalmB = useLeftB ? dPalmBL : dPalmBR;
  float dToesBL = (dPalmB < 0.048)
    ? sdSplayedDigits(qpB, tSpreadOuter, tBaseZ, tTipZ, -0.002, tBaseR, tTipR)
    : (dPalmB - 0.024);
  float dHindPaws = smin(dPalmB, dToesBL, 0.0045);
  if (dHindPaws < d + 0.004) {
    matId = MAT_PAW;
  }
  d = smin(d, dHindPaws, 0.012);

  // 5. Tail Nubbin
  float dTail = sdCapsule(
    p,
    uTailPos + float3(0.0, 0.0, 0.022),
    uTailPos + uTailDir,
    0.032,
    lerp(0.016, 0.024, quadMask)
  );
  if (dTail < d + 0.005) {
    matId = MAT_TAIL;
  }
  d = smin(d, dTail, 0.016);

  // 6. Recessed Eyes & Eyelids + 7. Pink Nose (only evaluated near face)
  if (dHeadRaw < 0.065) {
    float3 eyeRad = float3(0.0345, 0.0355, 0.0330);
    float dEyeL = sdEllipsoid(qEyeL, eyeRad);
    float dEyeR = sdEllipsoid(qEyeR, eyeRad);
    float dEyes = min(dEyeL, dEyeR);

    float3 qSymEye = float3(abs(qh.x) - 0.085, qh.y - 0.025, qh.z - 0.112);
    float dFurRim = sdEllipsoid(qSymEye - float3(0.0, 0.001, -0.010), float3(0.042, 0.043, 0.031));
    d = smin(d, dFurRim, 0.007);
    d = smax(d, -(dEyes - 0.0010), 0.003);

    float openAmt = clamp(uEyeOpen, 0.0, 1.08);
    float closeAmt = clamp(1.0 - openAmt, 0.0, 1.0);
    float alertWide = max(0.0, openAmt - 1.0) * 0.065;
    float eyeLat = clamp(qSymEye.x / 0.036, -1.0, 1.0);
    float cornerCurve = 0.0045 * eyeLat * eyeLat;

    float upperY = lerp(0.0345 + alertWide, -0.026, smoothstep(0.0, 0.96, closeAmt)) - cornerCurve * (1.0 - 0.55 * closeAmt);
    float lowerTarget = lerp(-0.016, -0.010, clamp(uHappyEyes, 0.0, 1.0));
    float lowerY = lerp(-0.0345 - alertWide * 0.5, lowerTarget, smoothstep(0.0, 1.0, closeAmt)) + cornerCurve * (1.0 - 0.65 * closeAmt);

    float closeSmooth = smoothstep(0.45, 1.0, closeAmt);
    float dLidShell = sdEllipsoid(qSymEye - float3(0.0, 0.0, 0.0012), float3(0.0382, 0.0394, lerp(0.0372, 0.0350, closeSmooth)));
    float dUpperLid = max(dLidShell, -(qSymEye.y - upperY));
    float dLowerLid = max(dLidShell, qSymEye.y - lowerY);
    float dLids = min(dUpperLid, dLowerLid);

    if (dEyes < d) {
      d = dEyes;
      matId = MAT_EYE;
    }
    if (dLids < d + 0.0005) {
      d = smin(d, dLids, lerp(0.0014, 0.0068, closeSmooth));
      matId = MAT_EYELID;
    }

    // 7. Pink Nose
    float3 qNose = qh - float3(0.0, -0.017 + sniffY, 0.192);
    float3 qNoseSym = float3(abs(qNose.x), qNose.y, qNose.z);
    float dNoseAlar = sdEllipsoid(qNoseSym - float3(0.0105, 0.0025, -0.002), float3(0.0155, 0.0125, 0.0145));
    float dNoseTip = sdEllipsoid(qNose - float3(0.0, -0.0055, 0.002), float3(0.0125, 0.0110, 0.0140));
    float dNoseBridge = sdCapsule(qNose, float3(0.0, 0.002, 0.001), float3(0.0, 0.015, -0.015), 0.011, 0.007);
    float dNose = smin(dNoseAlar, dNoseTip, 0.006);
    dNose = smin(dNose, dNoseBridge, 0.006);

    if (dNose < 0.040) {
      float dNostril = sdCapsule(
        qNoseSym,
        float3(0.0085, 0.0005, 0.0135),
        float3(0.0145, 0.0038, 0.0075),
        0.0032,
        0.0024
      );
      float dNoseSplit = sdCapsule(qNose, float3(0.0, -0.014, 0.012), float3(0.0, -0.002, 0.014), 0.0020, 0.0016);
      dNose = smax(dNose, -min(dNostril, dNoseSplit), 0.0022);
    }
    if (dNose < d + 0.0012) {
      matId = MAT_NOSE;
    }
    d = smin(d, dNose, 0.0045);
  }

  // 8. Held Sunflower Seed
  if (uHeldSeedAmount > 0.01) {
    float3 seedPosEff = lerp(uHeldSeedPos, rotatePointAround(uHeldSeedPos, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
    float3 qs = p - seedPosEff;
    qs.xz = rot2Mul(uHeldSeedSpin - torsoRot.y * frontArmTorsoW, qs.xz);
    qs.xy = rot2Mul(uHeldSeedTilt, qs.xy);
    float bite = clamp(uSeedBite, 0.0, 1.0);
    float lenScale = lerp(1.0, 0.24, bite);
    float radScale = lerp(1.0, 0.46, bite) * clamp(uHeldSeedAmount, 0.0, 1.0);
    float taper = clamp(1.0 - 0.35 * (qs.x / max(0.025, 0.120 * lenScale)), 0.52, 1.25);
    float3 seedRad = float3(0.126 * lenScale, 0.056 * taper * radScale, 0.074 * taper * radScale);
    float dSeed = sdEllipsoid(qs, max(seedRad, float3(0.005, 0.005, 0.005)));
    if (bite > 0.04) {
      float biteEdge = 0.095 * lenScale * (1.0 - 0.32 * bite);
      dSeed = smax(dSeed, qs.x - biteEdge, 0.005);
    }
    if (dSeed < d) {
      d = dSeed;
      matId = MAT_SEED;
    }
  }

  return float2(d, matId);
}

float mapHamsterShadow(float3 wp) {
  float3 p = toHamsterLocal(wp);
  float quadMask = clamp(1.0 - uUpright - uDangle, 0.0, 1.0);
  float torsoScale = clamp(1.0 - uSleepCurl, 0.0, 1.0);
  float3 torsoRot = uTorsoRot * torsoScale;
  float2 neckRot = uNeckRot * torsoScale;
  float3 upperPivot = lerp(float3(0.0, 0.18, -0.04), float3(0.0, 0.24, 0.0), uUpright);
  float frontArmTorsoW = clamp((uUpright - 0.35) / 0.45, 0.0, 1.0);

  float dTorso = sdEllipsoid(p - uRumpPos, uRumpRad * 0.88);
  float3 chestAnchor = rotatePointAround(uChestPos, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 pChest = rotateYXZ(p - chestAnchor, torsoRot.y, torsoRot.x, torsoRot.z);
  dTorso = smin(dTorso, sdEllipsoid(pChest, uChestRad * 0.88), 0.095);
  dTorso = smin(dTorso, sdEllipsoid(p - uBellyPos, uBellyRad * 0.88), 0.085);

  float3 neckBase = chestAnchor + applyRotYXZForward(float3(0.0, 0.030, 0.014), torsoRot.y, torsoRot.x, torsoRot.z);
  float3 headTorsoPos = rotatePointAround(uHeadPos, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 headEffPos = rotatePointAround(headTorsoPos, neckBase, neckRot.y, neckRot.x, 0.0);
  float3 headTotalRot = float3(torsoRot.x + neckRot.x + uHeadRot.x, torsoRot.y + neckRot.y + uHeadRot.y, torsoRot.z + uHeadRot.z);
  float3 qh = rotateYXZ(p - headEffPos, headTotalRot.y, headTotalRot.x, headTotalRot.z);

  float dHead = sdEllipsoid(qh - float3(0.0, 0.012, -0.024), float3(0.134, 0.118, 0.136));
  float d = smin(dTorso, dHead, 0.055);

  float3 qe = float3(abs(qh.x), qh.y, qh.z) - float3(0.125, 0.128 - 0.010 * quadMask, -0.020 - 0.012 * quadMask);
  qe.xz = rot2Mul(-0.24, qe.xz);
  qe.xy = rot2Mul(0.50 - 0.08 * quadMask, qe.xy);
  d = smin(d, sdEllipsoid(qe, float3(0.038, 0.048, 0.014)), 0.008);

  float3 shoulderLEff = rotatePointAround(uShoulderL, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 shoulderREff = rotatePointAround(uShoulderR, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z);
  float3 pawFLEff = lerp(uPawFL, rotatePointAround(uPawFL, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
  float3 pawFREff = lerp(uPawFR, rotatePointAround(uPawFR, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
  float dArms = min(
    sdCapsule(p, shoulderLEff, pawFLEff, 0.034, 0.020),
    sdCapsule(p, shoulderREff, pawFREff, 0.034, 0.020)
  );
  d = smin(d, dArms, 0.026);

  if (uHeldSeedAmount > 0.01) {
    float3 seedPosEff = lerp(uHeldSeedPos, rotatePointAround(uHeldSeedPos, upperPivot, torsoRot.y, torsoRot.x, torsoRot.z), frontArmTorsoW);
    d = min(d, length(p - seedPosEff) - 0.095 * clamp(uHeldSeedAmount, 0.0, 1.0));
  }
  return d;
}

// --- Prop SDFs ---

float2 mapHouse(float3 p) {
  float3 q = p - float3(0.0, 0.42, 0.0);
  float boxBody = sdRoundBox(q - float3(0.0, -0.14, 0.0), float3(0.42, 0.24, 0.30), 0.04);
  float3 qCyl = q - float3(0.0, 0.10, 0.0);
  qCyl.yz = qCyl.zy;
  float archTop = sdCylinderY(qCyl, 0.45, 0.31);
  float dOuter = min(boxBody, archTop);

  float3 qDoor = q - float3(-0.04, -0.16, 0.08);
  float doorBox = sdRoundBox(qDoor - float3(0.0, -0.10, 0.0), float3(0.17, 0.16, 0.32), 0.02);
  float3 qDoorCyl = qDoor - float3(0.0, 0.06, 0.0);
  qDoorCyl.yz = qDoorCyl.zy;
  float doorTop = sdCylinderY(qDoorCyl, 0.185, 0.32);
  float dDoorCut = min(doorBox, doorTop);

  float3 qHole = q - float3(0.25, 0.16, 0.28);
  float dPeepHole = length(qHole.xy) - 0.055;
  dPeepHole = max(dPeepHole, abs(qHole.z) - 0.09);

  float dWood = max(dOuter, -min(dDoorCut, dPeepHole));
  float dBack = sdRoundBox(q - float3(-0.04, -0.14, -0.08), float3(0.22, 0.28, 0.12), 0.02);

  if (dBack < dWood) {
    return float2(dBack, MAT_HOUSE_DARK);
  }
  return float2(dWood, MAT_HOUSE);
}

float2 mapLooseSeed(float3 p) {
  float3 q = p - float3(0.0, 0.085, 0.0);
  q.xz = rot2Mul(uSeedRot, q.xz);
  q.xy = rot2Mul(0.14, q.xy);
  float taper = clamp(1.0 - 0.35 * (q.x / 0.155), 0.52, 1.25);
  float d = sdEllipsoid(q, float3(0.165, 0.072 * taper, 0.098 * taper));
  return float2(d, MAT_SEED);
}

float2 mapBall(float3 p) {
  float3 sq = max(uBallSquash, float3(0.5, 0.5, 0.5));
  float3 q = (p - float3(0.0, 0.145, 0.0)) / sq;
  float d = (length(q) - 0.145) * min(sq.x, min(sq.y, sq.z));
  return float2(d, MAT_BALL);
}

float3 toDrawerLocal(float3 wp) {
  float3 p = wp;
  float sy = clamp(1.0 - uDrawerBounce * 0.42, 0.86, 1.16);
  float sxz = rsqrt(sy);
  p.y /= sy;
  p.xz /= sxz;
  p.y -= 0.04;
  p.xy = rot2Mul(-uDrawerTilt, p.xy);
  p.y += 0.04;
  float yaw = -0.44 * uDrawerFacing;
  p.xz = rot2Mul(-yaw, p.xz);
  return p;
}

float2 mapDrawerBox(float3 wp) {
  float3 p = toDrawerLocal(wp);

  float dOuterBox = sdRoundBox(p - float3(0.0, 0.195, 0.0), float3(0.135, 0.178, 0.148), 0.016);
  float dBayCut = sdRoundBox(p - float3(0.0, 0.278, 0.052), float3(0.112, 0.068, 0.132), 0.006);
  float dLowerCut = sdRoundBox(p - float3(0.0, 0.106, 0.156), float3(0.114, 0.068, 0.018), 0.004);
  float dBody = max(dOuterBox, -min(dBayCut, dLowerCut));

  float bodyMat = (-dBayCut < 0.022 || -dLowerCut < 0.016) ? MAT_DRAWER_CAVITY : MAT_DRAWER_BODY;

  float dLowFront = sdRoundBox(p - float3(0.0, 0.106, 0.152), float3(0.108, 0.062, 0.012), 0.006);
  float dLowHandle = sdRoundBox(p - float3(0.0, 0.112, 0.168), float3(0.036, 0.007, 0.006), 0.004);

  float slideZ = clamp(uDrawerOpen, 0.0, 1.2) * 0.172;
  float3 pd = p - float3(0.0, 0.278, slideZ);
  float dTrayOuter = sdRoundBox(pd - float3(0.0, -0.008, 0.022), float3(0.105, 0.054, 0.126), 0.005);
  float dTrayHollow = sdRoundBox(pd - float3(0.0, 0.020, 0.022), float3(0.089, 0.052, 0.110), 0.004);
  float dTray = max(dTrayOuter, -dTrayHollow);
  float dUpFront = sdRoundBox(pd - float3(0.0, 0.0, 0.152), float3(0.108, 0.062, 0.012), 0.006);
  float dUpHandle = sdRoundBox(pd - float3(0.0, 0.006, 0.168), float3(0.036, 0.007, 0.006), 0.004);

  float dFronts = min(dTray, min(dLowFront, dUpFront));
  float dHandles = min(dLowHandle, dUpHandle);

  float d = dBody;
  float matId = bodyMat;
  if (dFronts < d) {
    d = dFronts;
    matId = MAT_DRAWER_FRONT;
  }
  if (dHandles < d) {
    d = dHandles;
    matId = MAT_DRAWER_HANDLE;
  }

  if (uDrawerOpen > 0.06 && (uDrawerFiles > 0.5 || uDrawerOpen > 0.16)) {
    float pop = uDrawerPaperPop * 0.028;
    float3 pf1 = pd - float3(-0.006, 0.022 + pop * 0.6, 0.074);
    pf1.yz = rot2Mul(0.10, pf1.yz);
    float dP1 = sdRoundBox(pf1, float3(0.078, 0.044, 0.005), 0.002);

    float3 pf2 = pd - float3(0.005, 0.028 + pop, 0.036);
    pf2.yz = rot2Mul(0.05, pf2.yz);
    float dP2 = sdRoundBox(pf2, float3(0.072, 0.048, 0.005), 0.002);
    float dTab2 = sdRoundBox(pf2 - float3(-0.036, 0.050, 0.0), float3(0.023, 0.009, 0.005), 0.002);

    float dPapers = min(dP1, min(dP2, dTab2));
    if (uDrawerFiles > 1.5) {
      float3 pf3 = pd - float3(0.0, 0.023 + pop * 0.35, -0.004);
      pf3.yz = rot2Mul(0.02, pf3.yz);
      float dP3 = sdRoundBox(pf3, float3(0.075, 0.044, 0.005), 0.002);
      dPapers = min(dPapers, dP3);
    }
    if (dPapers < d) {
      d = dPapers;
      matId = MAT_DRAWER_PAPER;
    }
  }

  return float2(d, matId);
}

// --- Normals, AO & Soft Shadows ---

float mapHamsterDist(float3 wp) {
  float3 b, h;
  return mapHamster(wp, b, h).x;
}

float3 calcHamsterNormal(float3 wp) {
  static const float2 e = float2(0.0016, -0.0016);
  return normalize(
    e.xyy * mapHamsterDist(wp + e.xyy) +
    e.yyx * mapHamsterDist(wp + e.yyx) +
    e.yxy * mapHamsterDist(wp + e.yxy) +
    e.xxx * mapHamsterDist(wp + e.xxx)
  );
}

float3 calcHouseNormal(float3 p) {
  static const float2 e = float2(0.0025, -0.0025);
  return normalize(
    e.xyy * mapHouse(p + e.xyy).x +
    e.yyx * mapHouse(p + e.yyx).x +
    e.yxy * mapHouse(p + e.yxy).x +
    e.xxx * mapHouse(p + e.xxx).x
  );
}

float3 calcSeedNormal(float3 p) {
  static const float2 e = float2(0.002, -0.002);
  return normalize(
    e.xyy * mapLooseSeed(p + e.xyy).x +
    e.yyx * mapLooseSeed(p + e.yyx).x +
    e.yxy * mapLooseSeed(p + e.yxy).x +
    e.xxx * mapLooseSeed(p + e.xxx).x
  );
}

float3 calcDrawerNormal(float3 p) {
  static const float2 e = float2(0.0018, -0.0018);
  return normalize(
    e.xyy * mapDrawerBox(p + e.xyy).x +
    e.yyx * mapDrawerBox(p + e.yyx).x +
    e.yxy * mapDrawerBox(p + e.yxy).x +
    e.xxx * mapDrawerBox(p + e.xxx).x
  );
}

float calcDrawerAO(float3 p, float3 n) {
  float occ = 0.0;
  float dd0 = mapDrawerBox(p + n * 0.012).x;
  occ += max(0.0, 0.012 - dd0);
  float dd1 = mapDrawerBox(p + n * 0.032).x;
  occ += max(0.0, 0.032 - dd1) * 0.65;
  float dd2 = mapDrawerBox(p + n * 0.065).x;
  occ += max(0.0, 0.065 - dd2) * 0.35;
  return clamp(1.0 - 5.2 * occ, 0.28, 1.0);
}

float calcHamsterAO(float3 wp, float3 n) {
  float3 b, h;
  float occ = 0.0;
  float dd0 = mapHamster(wp + n * 0.014, b, h).x;
  occ += max(0.0, 0.014 - dd0);
  float dd1 = mapHamster(wp + n * 0.036, b, h).x;
  occ += max(0.0, 0.036 - dd1) * 0.72;
  float dd2 = mapHamsterShadow(wp + n * 0.072) + 0.024;
  occ += max(0.0, 0.072 - dd2) * 0.45;
  return clamp(1.0 - 3.15 * occ, 0.24, 1.0);
}

float calcHamsterShadow(float3 ro, float3 rd) {
  float res = 1.0;
  float t = 0.034;
  [loop]
  for (int i = 0; i < 8; i++) {
    float dd = mapHamsterShadow(ro + rd * t);
    res = min(res, 6.2 * dd / t);
    t += clamp(dd, 0.026, 0.16);
    if (res < 0.05 || t > 1.2) break;
  }
  return clamp(res, 0.30, 1.0);
}

// --- Coherent Procedural Fur & Material Shading ---

float computeHeadBlend(float3 headP) {
  float headDist = length((headP - float3(0.0, 0.014, 0.006)) / float3(0.255, 0.220, 0.235));
  float domeMask = 1.0 - smoothstep(0.78, 1.08, headDist);
  float collarMask = smoothstep(-0.165, -0.075, headP.y);
  return domeMask * collarMask;
}

float3 computeFurFlowCoord(float3 bodyP, float3 headP, float headBlend) {
  float3 flowHead = float3(
    headP.x * 132.0,
    headP.y * 84.0,
    headP.z * 38.0
  );

  float3 flowBodyQuad = float3(bodyP.x * 132.0, bodyP.y * 124.0, bodyP.z * 30.0);
  float3 flowBodyUp = float3(bodyP.x * 134.0, bodyP.y * 32.0, bodyP.z * 128.0);
  float3 flowBody = lerp(flowBodyQuad, flowBodyUp, clamp(uUpright, 0.0, 1.0));

  return lerp(flowBody, flowHead, headBlend);
}

float3 getHamsterFurColor(float3 bodyP, float3 headP, float headBlend, out float outStrand) {
  float3 deepUndercoat = float3(0.50, 0.27, 0.125);
  float3 goldenDeep = float3(0.65, 0.39, 0.200);
  float3 goldenRich = float3(0.77, 0.49, 0.275);
  float3 goldenWarm = float3(0.85, 0.59, 0.365);
  float3 crownDark = float3(0.45, 0.22, 0.095);
  float3 creamFur = float3(0.96, 0.92, 0.88);
  float3 creamMid = float3(0.90, 0.84, 0.785);
  float3 creamShadow = float3(0.81, 0.725, 0.655);

  float3 flowCoord = computeFurFlowCoord(bodyP, headP, headBlend);

  float tuftCluster = noise3(flowCoord * 0.55);
  float rawHair = noise3(flowCoord * 1.00 + float3(2.3, 5.1, 1.7));
  float fineVelvet = noise3(flowCoord * 1.48 + float3(7.4, 3.8, 9.1));
  float hairStrands = (rawHair - 0.5) * 0.036 + (fineVelvet - 0.5) * 0.022 + (tuftCluster - 0.5) * 0.014;
  float furStrand = hairStrands;
  outStrand = hairStrands;

  float undercoat = 0.35 * tuftCluster + 0.65 * rawHair;

  float cheekCurveY = -0.024 - 0.052 * smoothstep(0.02, 0.18, abs(headP.x)) + 0.020 * smoothstep(0.04, 0.16, headP.z);
  float headLow = 1.0 - smoothstep(cheekCurveY - 0.072, cheekCurveY + 0.056, headP.y + furStrand * 0.26);
  float muzzleMask = 1.0 - smoothstep(0.032, 0.118, length((headP - float3(0.0, -0.044, 0.148)) * float3(1.05, 1.24, 0.90)));
  float bridgeFeather = (1.0 - smoothstep(0.008, 0.052, abs(headP.x))) * (1.0 - smoothstep(-0.020, 0.055, headP.y)) * smoothstep(0.075, 0.155, headP.z) * 0.62;
  float cheekLowerCream = headLow * smoothstep(-0.095, 0.065, headP.z);
  float throatCream = (1.0 - smoothstep(-0.20, -0.055, headP.y)) * smoothstep(-0.06, 0.08, headP.z) * (1.0 - smoothstep(0.065, 0.175, abs(headP.x)));
  float headCream = clamp(max(max(max(muzzleMask, cheekLowerCream), throatCream), bridgeFeather) + furStrand * 0.14, 0.0, 1.0);

  float3 qOrb = float3(abs(headP.x) - 0.085, headP.y - 0.025, headP.z - 0.112);
  float orbitalShade = (1.0 - smoothstep(0.036, 0.062, length(qOrb))) * smoothstep(0.000, 0.030, qOrb.z);
  float3 qBlush = float3(abs(headP.x), headP.y, headP.z) - float3(0.104, -0.044, 0.078);
  float cheekBlush = exp(-dot(qBlush, qBlush) * 125.0) * (0.30 + 0.30 * clamp(uHappyEyes, 0.0, 1.0));

  float3 qFol = float3(abs(headP.x), headP.y, headP.z);
  float padArea = 1.0 - smoothstep(0.014, 0.042, length(qFol - float3(0.034, -0.050, 0.172)));
  float whiskerDots = smoothstep(0.78, 0.92, sin(qFol.x * 210.0) * cos(qFol.y * 210.0)) * padArea;
  float3 qLowerLip = (headP - float3(0.0, -0.068 + 0.006 * uSniffBob, 0.178)) * float3(2.2, 3.8, 2.4);
  float lowerLipMask = exp(-dot(qLowerLip, qLowerLip) * 120.0);

  float crownBlaze = (1.0 - smoothstep(0.012, 0.108, abs(headP.x))) * smoothstep(0.004, 0.115, headP.y) * (1.0 - smoothstep(0.01, 0.175, headP.z));
  float crownTopRich = smoothstep(0.03, 0.140, headP.y);
  float templeShade = (1.0 - smoothstep(0.035, 0.105, length(float3(abs(headP.x) - 0.125, headP.y - 0.110, headP.z + 0.025)))) * 0.28;

  float frontArmW = clamp((uUpright - 0.35) / 0.45, 0.0, 1.0);
  float armSleeveWarm = smoothstep(0.075, 0.185, abs(bodyP.x)) * smoothstep(0.18, 0.38, bodyP.y) * (1.0 - smoothstep(0.10, 0.24, bodyP.z)) * frontArmW;

  float quadLineY = 0.095 - (bodyP.x * bodyP.x) * 1.05 - max(0.0, -bodyP.z - 0.12) * 0.16 + smoothstep(0.10, 0.28, bodyP.z) * 0.055;
  float torsoCreamQuad = 1.0 - smoothstep(quadLineY - 0.062, quadLineY + 0.062, bodyP.y + furStrand * 0.25);

  float3 relBellyUp = bodyP - lerp(uMidPos, uBellyPos, 0.5);
  float flankWrapUp = (bodyP.x * bodyP.x) * 2.35;
  float ventralUp = relBellyUp.z - flankWrapUp;
  float upNapeCap = 1.0 - smoothstep(0.42, 0.54, bodyP.y) * (1.0 - smoothstep(0.00, 0.12, bodyP.z));
  float torsoCreamUp = smoothstep(-0.105, 0.068, ventralUp + furStrand * 0.25) * upNapeCap;

  float torsoCream = lerp(torsoCreamQuad, torsoCreamUp, clamp(uUpright, 0.0, 1.0));
  torsoCream = clamp(torsoCream * (1.0 - armSleeveWarm * 0.48), 0.0, 1.0);

  float backStripe = (1.0 - smoothstep(0.015, 0.115, abs(bodyP.x))) * smoothstep(0.15, 0.36, bodyP.y) * smoothstep(-0.44, 0.14, bodyP.z) * (1.0 - 0.58 * uUpright);
  float shoulderSaddle = smoothstep(0.24, 0.42, bodyP.y) * (1.0 - smoothstep(0.02, 0.16, abs(bodyP.x)));

  float creamBlend = lerp(torsoCream, headCream, headBlend);

  float3 goldColor = lerp(goldenDeep, goldenRich, clamp(0.42 + undercoat * 0.42 - shoulderSaddle * 0.14, 0.0, 1.0));
  goldColor = lerp(goldColor, goldenWarm, smoothstep(0.40, 0.85, rawHair) * 0.22);
  goldColor = lerp(goldColor, deepUndercoat, crownTopRich * 0.32 * headBlend);
  goldColor = lerp(goldColor, crownDark, crownBlaze * 0.44 * headBlend);
  goldColor = lerp(goldColor, crownDark, templeShade * 0.26 * headBlend);
  goldColor = lerp(goldColor, crownDark, backStripe * 0.26 * (1.0 - headBlend));
  goldColor = lerp(goldColor, deepUndercoat, orbitalShade * 0.24 * headBlend);
  goldColor += furStrand * float3(0.20, 0.13, 0.075);

  float outerBellyFade = clamp((abs(bodyP.x) / 0.24) * 0.45 + (1.0 - smoothstep(0.02, 0.22, bodyP.y)) * 0.38 * clamp(uUpright, 0.0, 1.0), 0.0, 1.0) * (1.0 - headBlend * 0.55);
  float3 creamBase = lerp(creamMid, creamShadow, outerBellyFade * 0.65 + (1.0 - tuftCluster) * 0.18);
  float3 creamColor = lerp(creamBase, creamFur, clamp(0.35 + rawHair * 0.42 - outerBellyFade * 0.30, 0.0, 1.0));
  creamColor += furStrand * float3(0.11, 0.095, 0.082);
  creamColor = lerp(creamColor, float3(0.98, 0.80, 0.75), cheekBlush * 0.30 * headBlend);
  creamColor = lerp(creamColor, float3(0.93, 0.64, 0.63), lowerLipMask * 0.48 * headBlend);
  creamColor = lerp(creamColor, float3(0.78, 0.65, 0.56), whiskerDots * 0.05 * headBlend);

  float transitionMid = creamBlend * (1.0 - creamBlend) * 4.0;
  float3 transitionTint = lerp(goldenWarm, creamMid, 0.52);
  float3 furOut = lerp(goldColor, creamColor, creamBlend);
  furOut = lerp(furOut, transitionTint, transitionMid * 0.18);
  return furOut;
}

float3 shadeHamster(float3 wp, float3 rd, float3 bodyP, float3 headP, float matId) {
  float3 n = calcHamsterNormal(wp);
  float headBlend = computeHeadBlend(headP);
  float furStrandVal = 0.0;

  float detailNoise = 0.5;
  if (matId == MAT_FUR_BODY || matId == MAT_FUR_HEAD || matId == MAT_TAIL || matId == MAT_EYELID) {
    float3 nCoord = computeFurFlowCoord(bodyP, headP, headBlend);
    float nCenter = noise3(nCoord);
    float nA = noise3(nCoord + float3(0.35, 0.0, 0.0)) - nCenter;
    float nB = noise3(nCoord + float3(0.0, 0.35, 0.18)) - nCenter;
    float furBumpScale = (matId == MAT_EYELID) ? 0.025 : 0.048;
    n = normalize(n + float3(nA, nB, -nA * 0.5) * furBumpScale * 2.2);
    detailNoise = nCenter;
  } else if (matId == MAT_NOSE) {
    detailNoise = noise3(headP * 220.0);
    float nb = detailNoise - 0.5;
    n = normalize(n + float3(nb, -nb * 0.7, nb * 0.5) * 0.07);
  } else if (matId == MAT_PAW || matId == MAT_EAR_INNER || matId == MAT_EAR_OUTER) {
    float3 grainCoord = (matId == MAT_PAW) ? (bodyP * 115.0) : (headP * 110.0);
    detailNoise = noise3(grainCoord);
    float sg = detailNoise - 0.5;
    n = normalize(n + float3(sg, -sg * 0.6, sg * 0.5) * 0.055);
  }

  float3 keyDir = normalize(float3(-0.44, 0.79, 0.43));
  float3 fillDir = normalize(float3(0.66, 0.34, 0.54));
  float3 rimDir = normalize(float3(0.15, 0.55, -0.82));

  float ndlFill = max(dot(n, fillDir), 0.0);
  float hemi = 0.5 + 0.5 * n.y;
  float ao = calcHamsterAO(wp, n);
  float shadow = (uQuality >= 1) ? calcHamsterShadow(wp + n * 0.008, keyDir) : 1.0;

  float3 albedo = float3(0.8, 0.8, 0.8);
  float gloss = 0.0;
  float rimStrength = 0.28;
  float earSubsurface = 0.0;

  float3 baseFurColor = float3(0.8, 0.8, 0.8);
  bool isFurMat = (matId == MAT_FUR_BODY || matId == MAT_FUR_HEAD || matId == MAT_EYELID || matId == MAT_TAIL);
  if (isFurMat) {
    baseFurColor = getHamsterFurColor(bodyP, headP, headBlend, furStrandVal);
  }

  if (matId == MAT_FUR_BODY || matId == MAT_FUR_HEAD) {
    albedo = baseFurColor;
    float3 qMouthCleft = headP - float3(0.0, -0.056 + 0.006 * uSniffBob, 0.188);
    float3 qmc = qMouthCleft * float3(2.8, 1.8, 2.2);
    float mouthGroove = exp(-dot(qmc, qmc) * 180.0);
    albedo = lerp(albedo, float3(0.76, 0.54, 0.51), mouthGroove * 0.48 * headBlend);
    rimStrength = 0.26 * (1.0 - 0.38 * max(n.y, 0.0));
  } else if (matId == MAT_EYELID) {
    float3 qSymEye = float3(abs(headP.x) - 0.085, headP.y - 0.025, headP.z - 0.112);
    float ex = clamp(qSymEye.x / 0.032, -1.0, 1.0);
    float happyBlend = clamp(uHappyEyes * 1.55, 0.0, 1.0);
    float arcSleep = -0.0155 + 0.0055 * (ex * ex);
    float arcHappy = 0.0015 - 0.0150 * (ex * ex);
    float curveY = lerp(arcSleep, arcHappy, happyBlend);
    float lashDist = abs(qSymEye.y - curveY);
    float lashThickness = 0.0034 * (1.0 - 0.20 * ex * ex);
    float closeAmtSh = clamp(1.0 - uEyeOpen, 0.0, 1.0);
    float lashMask = (1.0 - smoothstep(lashThickness, lashThickness + 0.0032, lashDist))
      * (1.0 - smoothstep(0.76, 1.00, abs(ex)))
      * smoothstep(0.45, 0.82, closeAmtSh)
      * smoothstep(0.002, 0.016, qSymEye.z);
    float3 lidBase = lerp(baseFurColor, baseFurColor * float3(0.98, 0.94, 0.91), 0.12);
    albedo = lerp(lidBase, float3(0.14, 0.07, 0.04), lashMask * 0.94);
    rimStrength = 0.22;
  } else if (matId == MAT_EAR_OUTER) {
    float earRimEdge = smoothstep(0.18, 0.68, 1.0 - abs(dot(n, -rd)));
    albedo = lerp(float3(0.24, 0.13, 0.088), float3(0.41, 0.23, 0.155), detailNoise * 0.55 + earRimEdge * 0.45);
    rimStrength = 0.28;
    earSubsurface = 0.22;
  } else if (matId == MAT_EAR_INNER) {
    float earConchAO = smoothstep(0.36, 0.92, ao);
    float earSkinNoise = (detailNoise - 0.5) * 0.05;
    float edgeSoft = smoothstep(0.05, 0.35, dot(n, -rd));
    float3 conchCol = lerp(float3(0.56, 0.28, 0.27), float3(0.90, 0.61, 0.58), earConchAO) + earSkinNoise;
    albedo = lerp(float3(0.32, 0.17, 0.12), conchCol, edgeSoft);
    gloss = 0.05;
    rimStrength = 0.18;
    earSubsurface = 0.36;
  } else if (matId == MAT_PAW) {
    float skinGrain = (detailNoise - 0.5) * 0.04;
    float knuckleCrease = 1.0 - smoothstep(0.48, 0.88, ao);
    float dNBL = length(bodyP - uPawBL);
    float dNBR = length(bodyP - uPawBR);
    float dNFL = length(bodyP - uPawFL);
    float dNFR = length(bodyP - uPawFR);
    float nearPawZ = (dNBL <= dNBR && dNBL <= dNFL && dNBL <= dNFR) ? uPawBL.z
      : ((dNBR <= dNFL && dNBR <= dNFR) ? uPawBR.z
      : ((dNFL <= dNFR) ? uPawFL.z : uPawFR.z));
    float pawDistFwd = bodyP.z - nearPawZ;
    float cuffBlend = smoothstep(-0.020, -0.002, pawDistFwd);
    float nailTip = smoothstep(0.032, 0.047, pawDistFwd) * (1.0 - smoothstep(0.005, 0.025, abs(n.y))) * step(-0.2, n.y);
    float3 pawPink = lerp(float3(0.96, 0.72, 0.69), float3(0.75, 0.42, 0.43), knuckleCrease * 0.78) + skinGrain;
    pawPink = lerp(pawPink, float3(0.97, 0.92, 0.88), nailTip * 0.45);
    albedo = lerp(float3(0.96, 0.91, 0.86), pawPink, cuffBlend);
    gloss = 0.14;
    rimStrength = 0.18;
  } else if (matId == MAT_TAIL) {
    float3 tailDirNorm = normalize(uTailDir + float3(0.0, 0.0, -0.001));
    float tailT = smoothstep(0.012, 0.058, dot(bodyP - uTailPos, tailDirNorm));
    float tailGrain = (detailNoise - 0.5) * 0.05;
    float3 tailTipCol = float3(0.88, 0.64, 0.56) + tailGrain;
    albedo = lerp(baseFurColor, tailTipCol, tailT * 0.82);
    gloss = 0.02 * tailT;
    rimStrength = 0.18;
  } else if (matId == MAT_NOSE) {
    float sniffYN = 0.006 * uSniffBob;
    float3 qN = headP - float3(0.0, -0.017 + sniffYN, 0.192);
    float nostrilShadow = 1.0 - smoothstep(0.44, 0.84, ao);
    float topBridgeFade = smoothstep(0.005, 0.016, qN.y);
    float rhinariumBump = (detailNoise - 0.5) * 0.04;
    float3 nosePink = lerp(float3(0.95, 0.60, 0.61), float3(0.67, 0.28, 0.31), nostrilShadow * 0.82) + rhinariumBump;
    albedo = lerp(nosePink, float3(0.95, 0.79, 0.75), topBridgeFade * 0.56);
    gloss = lerp(0.48, 0.08, topBridgeFade);
    rimStrength = 0.22;
  } else if (matId == MAT_EYE) {
    albedo = float3(0.010, 0.008, 0.009);
    gloss = 1.0;
    rimStrength = 0.0;
  } else if (matId == MAT_SEED) {
    float torsoScaleS = clamp(1.0 - uSleepCurl, 0.0, 1.0);
    float3 torsoRotS = uTorsoRot * torsoScaleS;
    float3 upperPivotS = lerp(float3(0.0, 0.18, -0.04), float3(0.0, 0.24, 0.0), uUpright);
    float frontArmTorsoWS = clamp((uUpright - 0.35) / 0.45, 0.0, 1.0);
    float3 seedPosEff = lerp(uHeldSeedPos, rotatePointAround(uHeldSeedPos, upperPivotS, torsoRotS.y, torsoRotS.x, torsoRotS.z), frontArmTorsoWS);
    float3 qs = bodyP - seedPosEff;
    qs.xz = rot2Mul(uHeldSeedSpin - torsoRotS.y * frontArmTorsoWS, qs.xz);
    qs.xy = rot2Mul(uHeldSeedTilt, qs.xy);
    float stripe = sin(atan2(qs.y, qs.z) * 5.0 + qs.x * 16.0);
    float sMask = smoothstep(-0.18, 0.18, stripe);
    albedo = lerp(float3(0.16, 0.15, 0.17), float3(0.93, 0.91, 0.87), sMask);
    gloss = 0.20;
    rimStrength = 0.12;
  }

  float wrapKey = clamp((dot(n, keyDir) + 0.36) / 1.36, 0.0, 1.0);
  float bounceFloor = max(-n.y, 0.0) * (1.0 - 0.65 * uDangle) * 0.14;
  float furAO = lerp(0.62, 1.0, smoothstep(0.24, 0.96, ao));
  float3 aoTint = isFurMat
    ? (lerp(float3(0.92, 0.72, 0.60), float3(1.0, 1.0, 1.0), furAO) * lerp(0.76, 1.0, furAO))
    : (lerp(float3(0.84, 0.69, 0.60), float3(1.0, 1.0, 1.0), ao) * ao);
  float shadowTerm = isFurMat ? (0.48 * shadow + 0.52) : (0.64 * shadow + 0.36);

  float3 lighting =
    float3(1.04, 0.97, 0.89) * wrapKey * shadowTerm * 0.68 +
    float3(0.92, 0.91, 0.93) * ndlFill * 0.20 +
    lerp(float3(0.76, 0.64, 0.56), float3(1.00, 0.96, 0.91), hemi) * 0.34 +
    float3(0.99, 0.90, 0.82) * bounceFloor;

  float3 color = albedo * lighting * aoTint;

  float fresnel = pow(max(clamp(1.0 - max(dot(n, -rd), 0.0), 0.0, 1.0), 1e-5), 2.8);
  float backRim = max(dot(n, rimDir), 0.0);
  float guardRim = 1.0 + furStrandVal * 0.55;
  float fresnelOcc = smoothstep(0.46, 0.86, ao);
  color += albedo * fresnel * rimStrength * (0.55 + 0.45 * backRim) * (isFurMat ? furAO : ao) * fresnelOcc * guardRim;
  if (earSubsurface > 0.01) {
    float backlit = pow(max(dot(-rd, keyDir) * 0.5 + 0.5, 1e-5), 2.0) * (0.35 + 0.65 * fresnel);
    color += float3(0.92, 0.38, 0.34) * earSubsurface * backlit * 0.30;
  }

  if (gloss > 0.01) {
    float3 hKey = normalize(keyDir - rd);
    if (matId == MAT_EYE) {
      float torsoScaleE = clamp(1.0 - uSleepCurl, 0.0, 1.0);
      float3 gazeShift = applyRotYXZForward(
        float3(uEyeGaze.x * 0.18, uEyeGaze.y * 0.18, 0.0),
        uHeadRot.y + (uNeckRot.y + uTorsoRot.y) * torsoScaleE,
        uHeadRot.x + (uNeckRot.x + uTorsoRot.x) * torsoScaleE,
        uHeadRot.z + uTorsoRot.z * torsoScaleE
      );
      gazeShift.yz = rot2Mul(uPetPitch, gazeShift.yz);
      gazeShift.xy = rot2Mul(uPetTilt, gazeShift.xy);
      gazeShift.xz = rot2Mul(uPetYaw, gazeShift.xz);
      float3 nEye = normalize(n + gazeShift);

      float3 eyeCenterLocal = float3((headP.x < 0.0) ? -0.085 : 0.085, 0.025, 0.112);
      float3 eyeUnit = normalize((headP - eyeCenterLocal) / float3(0.0345, 0.0355, 0.0330));
      float sideSign = (headP.x < 0.0) ? -1.0 : 1.0;
      float3 opticalAxis = normalize(float3(sideSign * 0.22 + uEyeGaze.x, uEyeGaze.y + 0.02, 0.96));
      float irisMix = 1.0 - smoothstep(0.60, 0.92, dot(eyeUnit, opticalAxis));
      float3 eyeBase = lerp(float3(0.007, 0.006, 0.007), float3(0.042, 0.024, 0.015), irisMix);

      float3 reflDir = reflect(rd, nEye);
      float corneaFresnel = 0.036 + 0.30 * pow(max(clamp(1.0 - max(dot(nEye, -rd), 0.0), 0.0, 1.0), 1e-5), 4.0);
      float skyRefl = smoothstep(-0.08, 0.68, reflDir.y) * (0.55 + 0.45 * smoothstep(-0.35, 0.35, reflDir.x));
      float catchDisc = smoothstep(0.955, 0.988, dot(reflDir, normalize(float3(-0.46, 0.74, 0.49))));
      float catchPrimary = pow(max(dot(reflDir, keyDir), 1e-5), 115.0);
      float catchSecondary = smoothstep(0.94, 0.985, dot(reflDir, normalize(float3(0.56, -0.18, 0.80)))) * 0.25
        + pow(max(dot(reflDir, fillDir), 1e-5), 72.0);

      float lidOcclusion = smoothstep(0.24, 0.68, ao);
      float3 envBounce = float3(0.82, 0.88, 0.96) * skyRefl * corneaFresnel * 0.58 * ao;
      float3 catchLights =
        (float3(1.00, 0.99, 0.96) * (catchPrimary * 0.80 + catchDisc * 0.92) +
         float3(0.86, 0.91, 0.99) * (catchSecondary * 0.22)) * lidOcclusion;

      color = eyeBase * (0.45 + 0.55 * ao) + envBounce + catchLights;
    } else {
      float spec = pow(max(dot(n, hKey), 1e-5), 28.0);
      color += float3(1.0, 0.94, 0.92) * spec * gloss * 0.38;
    }
  }

  return color;
}

// --- Ray Setup Helper ---

void buildEntityRay(
  float2 fragCoord,
  float2 screenAnchor,
  float scalePx,
  float boundRadius,
  out float3 ro,
  out float3 rd,
  out bool hitBound,
  out float2 tRange
) {
  // SV_Position.xy in D3D11 is already top-left origin with Y pointing down
  float2 pixelPos = fragCoord;
  float2 centerPx = screenAnchor - float2(0.0, 0.34 * scalePx);
  float2 deltaCenter = pixelPos - centerPx;
  float maxScreenRad = scalePx * boundRadius * 1.25;
  if (dot(deltaCenter, deltaCenter) > maxScreenRad * maxScreenRad) {
    ro = float3(0.0, 0.0, 0.0);
    rd = float3(0.0, 0.0, 1.0);
    hitBound = false;
    tRange = float2(0.0, 0.0);
    return;
  }

  float2 deltaPx = pixelPos - screenAnchor;
  float2 localXY = float2(deltaPx.x, -deltaPx.y) / max(scalePx, 1.0);

  float camPitch = -0.20;
  float camDist = 6.5;
  float3 target = float3(0.0, 0.34, 0.0);
  float3 camFwd = normalize(float3(0.0, sin(camPitch), -cos(camPitch)));
  float3 camRight = float3(1.0, 0.0, 0.0);
  float3 camUp = cross(camRight, camFwd);

  float3 camCenter = target - camFwd * camDist;
  float3 planePos = target + camRight * localXY.x + camUp * (localXY.y - 0.34);
  ro = camCenter + (planePos - target) * 0.72;
  rd = normalize(planePos - ro);

  float3 oc = ro - target;
  float b = dot(oc, rd);
  float c = dot(oc, oc) - boundRadius * boundRadius;
  float disc = b * b - c;
  hitBound = disc > 0.0;
  if (hitBound) {
    float s = sqrt(disc);
    tRange = float2(max(0.0, -b - s), max(0.0, -b + s));
  } else {
    tRange = float2(0.0, 0.0);
  }
}

void buildOrbitRay(float2 fragCoord, out float3 ro, out float3 rd) {
  float2 glCoord = float2(fragCoord.x, uResolution.y - fragCoord.y);
  float2 uv = (glCoord - 0.5 * uResolution) / min(uResolution.x, uResolution.y);
  float3 target = float3(0.0, 0.34, 0.0);
  float cy = cos(uCamYaw);
  float sy = sin(uCamYaw);
  float cp = cos(uCamPitch);
  float sp = sin(uCamPitch);
  ro = target + uCamDist * float3(sy * cp, sp, cy * cp);
  float3 fwd = normalize(target - ro);
  float3 right = normalize(cross(fwd, float3(0.0, 1.0, 0.0)));
  float3 up = cross(right, fwd);
  rd = normalize(fwd * 2.1 + right * uv.x + up * uv.y);
}

// --- Raymarch Entity Passes ---

float4 blendOver(float4 fg, float4 bg) {
  float outA = fg.a + bg.a * (1.0 - fg.a);
  if (outA < 1e-4) return float4(0.0, 0.0, 0.0, 0.0);
  float3 outRGB = (fg.rgb * fg.a + bg.rgb * bg.a * (1.0 - fg.a)) / outA;
  return float4(outRGB, outA);
}

float4 renderHamsterPixel(float2 fragCoord) {
  if (uVisible < 0.5) return float4(0.0, 0.0, 0.0, 0.0);

  float3 ro, rd;
  bool hitBound = true;
  float2 tRange = float2(0.5, 12.0);
  if (uOrbitMode > 0.5) {
    buildOrbitRay(fragCoord, ro, rd);
  } else {
    buildEntityRay(fragCoord, uPetScreenPos, uPetScalePx, 0.64, ro, rd, hitBound, tRange);
    if (!hitBound) return float4(0.0, 0.0, 0.0, 0.0);
  }

  float groundAlpha = 0.0;
  if (rd.y < -0.01) {
    float tg = -ro.y / rd.y;
    if (tg > 0.0) {
      float3 gp = ro + rd * tg;
      float3 localGp = gp;
      localGp.xz = rot2Mul(-uPetYaw, localGp.xz);
      float shadowScale = lerp(1.0, 0.72, uDangle);
      float gd = length(localGp.xz / float2(0.32 * shadowScale, lerp(0.46, 0.32, uUpright) * shadowScale));
      groundAlpha = exp(-gd * gd * 2.2) * lerp(0.28, 0.12, uDangle);
    }
  }

  // Tight inner SDF bounding sphere skip: rays outside the hamster silhouette keep ground shadow at 0 raymarch steps
  if (uOrbitMode < 0.5) {
    float3 innerCenter = float3(0.0, lerp(0.29, 0.35, uUpright), 0.0);
    float innerRad = 0.54;
    float3 ocIn = ro - innerCenter;
    float bIn = dot(ocIn, rd);
    float cIn = dot(ocIn, ocIn) - innerRad * innerRad;
    float discIn = bIn * bIn - cIn;
    if (discIn <= 0.0) {
      if (groundAlpha > 0.005) {
        return float4(0.14, 0.09, 0.06, groundAlpha);
      }
      return float4(0.0, 0.0, 0.0, 0.0);
    }
    float sIn = sqrt(discIn);
    tRange = float2(max(0.0, -bIn - sIn), max(0.0, -bIn + sIn));
  }

  int maxSteps = (uQuality == 2) ? 72 : ((uQuality == 1) ? 58 : 48);
  float t = (uOrbitMode > 0.5) ? 0.5 : max(4.7, tRange.x);
  float maxT = (uOrbitMode > 0.5) ? 12.0 : min(8.7, tRange.y);
  bool hit = false;
  float3 hitBodyP = float3(0.0, 0.0, 0.0);
  float3 hitHeadP = float3(0.0, 0.0, 0.0);
  float hitMat = MAT_FUR_BODY;
  float minDist = 1e6;
  float minT = t;
  float3 minBodyP = float3(0.0, 0.0, 0.0);
  float3 minHeadP = float3(0.0, 0.0, 0.0);
  float minMat = MAT_FUR_BODY;

  [loop]
  for (int i = 0; i < 72; i++) {
    if (i >= maxSteps) break;
    float3 wp = ro + rd * t;
    float2 res = mapHamster(wp, hitBodyP, hitHeadP);
    if (res.x < minDist) {
      minDist = res.x;
      minT = t;
      minBodyP = hitBodyP;
      minHeadP = hitHeadP;
      minMat = res.y;
    }
    if (res.x < 0.0009) {
      hit = true;
      hitMat = res.y;
      break;
    }
    t += max(res.x * 0.72, 0.0020);
    if (t > maxT) break;
  }

  float edgeWidth = (uOrbitMode > 0.5) ? 0.0042 : (1.15 / max(uPetScalePx, 60.0));
  if (!hit && minDist >= edgeWidth) {
    if (groundAlpha > 0.005) {
      return float4(0.14, 0.09, 0.06, groundAlpha);
    }
    return float4(0.0, 0.0, 0.0, 0.0);
  }

  float3 shadeWp;
  float3 shadeBodyP = minBodyP;
  float3 shadeHeadP = minHeadP;
  float shadeMat = minMat;
  float cov = 1.0;

  if (hit) {
    float3 wp = ro + rd * t;
    float2 ref1 = mapHamster(wp, shadeBodyP, shadeHeadP);
    t += ref1.x;
    shadeWp = ro + rd * t;
    shadeMat = ref1.y;
  } else {
    cov = 1.0 - smoothstep(0.0, edgeWidth, minDist);
    shadeWp = ro + rd * minT;
  }

  float3 col = shadeHamster(shadeWp, rd, shadeBodyP, shadeHeadP, shadeMat);
  if (cov < 0.999 && groundAlpha > 0.005) {
    return blendOver(float4(col, cov), float4(0.14, 0.09, 0.06, groundAlpha));
  }
  return float4(col, cov);
}

float4 renderHousePixel(float2 fragCoord) {
  if (uHouseVisible < 0.5 || uOrbitMode > 0.5) return float4(0.0, 0.0, 0.0, 0.0);
  float3 ro, rd;
  bool hitBound;
  float2 tRange;
  float2 anchor = uHouseScreenPos + float2(0.0, -uHouseBounce * 10.0);
  buildEntityRay(fragCoord, anchor, uHouseScalePx, 1.05, ro, rd, hitBound, tRange);
  if (!hitBound) return float4(0.0, 0.0, 0.0, 0.0);

  static const float3 houseOffset = float3(0.0, 0.0, -0.30);

  float t = max(4.9, tRange.x);
  float maxT = min(8.6, tRange.y);
  bool hit = false;
  float hitMat = MAT_HOUSE;
  [loop]
  for (int i = 0; i < 32; i++) {
    float3 wp = ro + rd * t - houseOffset;
    wp.xz = rot2Mul(-0.26, wp.xz);
    float2 res = mapHouse(wp);
    if (res.x < 0.0018) {
      hit = true;
      hitMat = res.y;
      break;
    }
    t += res.x;
    if (t > maxT) break;
  }

  if (!hit) {
    if (rd.y < -0.01) {
      float tg = -ro.y / rd.y;
      if (tg > 0.0) {
        float3 gp = ro + rd * tg - houseOffset;
        gp.xz = rot2Mul(-0.26, gp.xz);
        float gd = length(gp.xz / float2(0.56, 0.42));
        float ga = exp(-gd * gd * 2.4) * 0.18;
        if (ga > 0.005) return float4(0.14, 0.09, 0.06, ga);
      }
    }
    return float4(0.0, 0.0, 0.0, 0.0);
  }

  float3 wp = ro + rd * t - houseOffset;
  wp.xz = rot2Mul(-0.26, wp.xz);
  float3 n = calcHouseNormal(wp);
  float3 keyDir = normalize(float3(-0.45, 0.80, 0.40));
  float ndl = max(dot(n, keyDir), 0.0);

  float3 col;
  if (hitMat == MAT_HOUSE_DARK) {
    col = float3(0.14, 0.09, 0.07) * (0.5 + 0.5 * ndl);
  } else {
    float grain = noise3(wp * float3(4.0, 26.0, 6.0));
    float3 wood = lerp(float3(0.84, 0.72, 0.57), float3(0.75, 0.61, 0.46), grain);
    col = wood * (0.48 + 0.52 * ndl);
    col = lerp(col, float3(0.76, 0.72, 0.68), 0.10);
  }
  return float4(col, 1.0);
}

float4 renderLooseSeedPixel(float2 fragCoord) {
  if (uSeedVisible < 0.5 || uOrbitMode > 0.5) return float4(0.0, 0.0, 0.0, 0.0);
  float3 ro, rd;
  bool hitBound;
  float2 tRange;
  buildEntityRay(fragCoord, uSeedScreenPos, uSeedScalePx, 0.48, ro, rd, hitBound, tRange);
  if (!hitBound) return float4(0.0, 0.0, 0.0, 0.0);

  float t = max(5.2, tRange.x);
  float maxT = min(7.8, tRange.y);
  bool hit = false;
  [loop]
  for (int i = 0; i < 32; i++) {
    float3 wp = ro + rd * t;
    float d = mapLooseSeed(wp).x;
    if (d < 0.0015) {
      hit = true;
      break;
    }
    t += d;
    if (t > maxT) break;
  }

  if (!hit) {
    if (rd.y < -0.01) {
      float tg = -ro.y / rd.y;
      if (tg > 0.0) {
        float3 gp = ro + rd * tg;
        float gd = length(gp.xz / float2(0.19, 0.13));
        float ga = exp(-gd * gd * 2.5) * 0.22;
        if (ga > 0.005) return float4(0.14, 0.09, 0.06, ga);
      }
    }
    return float4(0.0, 0.0, 0.0, 0.0);
  }

  float3 wp = ro + rd * t;
  float3 n = calcSeedNormal(wp);
  float3 q = wp - float3(0.0, 0.085, 0.0);
  q.xz = rot2Mul(uSeedRot, q.xz);
  q.xy = rot2Mul(0.14, q.xy);
  float stripe = sin(atan2(q.y, q.z) * 5.0 + q.x * 16.0);
  float3 albedo = lerp(float3(0.16, 0.15, 0.17), float3(0.93, 0.91, 0.87), smoothstep(-0.18, 0.18, stripe));
  float3 keyDir = normalize(float3(-0.45, 0.82, 0.45));
  float ndl = max(dot(n, keyDir), 0.0);
  float3 h = normalize(keyDir - rd);
  float spec = pow(max(dot(n, h), 1e-5), 32.0);
  float3 col = albedo * (0.45 + 0.62 * ndl) + float3(0.28, 0.28, 0.28) * spec;
  return float4(col, 1.0);
}

float4 renderBallPixel(float2 fragCoord) {
  if (uBallVisible < 0.5 || uOrbitMode > 0.5) return float4(0.0, 0.0, 0.0, 0.0);

  float2 pixelPos = fragCoord;
  float groundAlpha = 0.0;
  if (uBallShadowAlpha > 0.004) {
    float2 sg = (pixelPos - uBallShadowPos) / max(uBallShadowRad, float2(1.0, 1.0));
    float gd2 = dot(sg, sg);
    if (gd2 < 3.6) {
      groundAlpha = exp(-gd2 * 2.5) * uBallShadowAlpha;
    }
  }

  float3 ro, rd;
  bool hitBound;
  float2 tRange;
  buildEntityRay(fragCoord, uBallScreenPos, uBallScalePx, 0.58, ro, rd, hitBound, tRange);
  if (!hitBound) {
    if (groundAlpha > 0.004) return float4(0.14, 0.09, 0.06, groundAlpha);
    return float4(0.0, 0.0, 0.0, 0.0);
  }

  float t = max(5.1, tRange.x);
  float maxT = min(7.8, tRange.y);
  bool hit = false;
  float minDist = 1e6;
  float minT = t;
  [loop]
  for (int i = 0; i < 44; i++) {
    float3 wp = ro + rd * t;
    float d = mapBall(wp).x;
    if (d < minDist) {
      minDist = d;
      minT = t;
    }
    if (d < 0.0008) {
      hit = true;
      break;
    }
    t += d * 0.85;
    if (t > maxT) break;
  }

  float edgeWidth = 1.25 / max(uBallScalePx, 60.0);
  if (!hit && minDist >= edgeWidth) {
    if (groundAlpha > 0.004) return float4(0.14, 0.09, 0.06, groundAlpha);
    return float4(0.0, 0.0, 0.0, 0.0);
  }

  float cov = hit ? 1.0 : (1.0 - smoothstep(0.0, edgeWidth, minDist));
  float3 wp = ro + rd * (hit ? t : minT);
  float3 sq = max(uBallSquash, float3(0.5, 0.5, 0.5));
  float3 localUnit = (wp - float3(0.0, 0.145, 0.0)) / sq;
  float3 n = normalize(localUnit / sq);
  float3 rn = normalize(localUnit);
  rn.xz = rot2Mul(uBallRotY, rn.xz);
  rn.yz = rot2Mul(uBallRot.x, rn.yz);
  rn.xy = rot2Mul(-uBallRot.y, rn.xy);
  float ang = atan2(rn.y, rn.x);
  float sector = floor(glslMod((ang + 3.14159265) / 1.5707963, 4.0));
  float3 p0 = float3(0.92, 0.23, 0.20);
  float3 p1 = float3(0.96, 0.76, 0.18);
  float3 p2 = float3(0.22, 0.64, 0.90);
  float3 p3 = float3(0.95, 0.93, 0.87);
  float3 panelCol = (sector < 0.5) ? p0 : ((sector < 1.5) ? p1 : ((sector < 2.5) ? p2 : p3));
  float seamLine = 1.0 - smoothstep(0.015, 0.08, abs(sin(ang * 2.0)));
  float capMask = smoothstep(0.82, 0.91, abs(rn.z));
  float3 albedo = lerp(panelCol, float3(0.96, 0.93, 0.88), max(seamLine * 0.65, capMask));
  float3 keyDir = normalize(float3(-0.45, 0.80, 0.45));
  float ndl = max(dot(n, keyDir), 0.0);
  float bounce = max(-n.y, 0.0) * 0.14;
  float3 col = albedo * (0.46 + 0.60 * ndl + bounce);
  if (hit) {
    float3 h = normalize(keyDir - rd);
    float spec = pow(max(dot(n, h), 1e-5), 46.0);
    col += float3(0.42, 0.42, 0.42) * spec;
  }
  if (cov < 0.999 && groundAlpha > 0.004) {
    return blendOver(float4(col, cov), float4(0.14, 0.09, 0.06, groundAlpha));
  }
  return float4(col, cov);
}

float4 renderDrawerBoxPixel(float2 fragCoord) {
  float op = clamp(uDrawerOpacity, 0.0, 1.0);
  if (uDrawerVisible < 0.5 || op <= 0.005 || uDrawerScalePx < 4.0 || uOrbitMode > 0.5) {
    return float4(0.0, 0.0, 0.0, 0.0);
  }
  float3 ro, rd;
  bool hitBound;
  float2 tRange;
  buildEntityRay(fragCoord, uDrawerScreenPos, uDrawerScalePx, 0.72, ro, rd, hitBound, tRange);
  if (!hitBound) return float4(0.0, 0.0, 0.0, 0.0);

  float groundAlpha = 0.0;
  if (rd.y < -0.01) {
    float tg = -ro.y / rd.y;
    if (tg > 0.0) {
      float3 gp = ro + rd * tg;
      float yaw = -0.44 * uDrawerFacing;
      gp.xz = rot2Mul(-yaw, gp.xz);
      gp.z -= uDrawerOpen * 0.045;
      float gd = length(gp.xz / float2(0.19, 0.20 + uDrawerOpen * 0.05));
      groundAlpha = exp(-gd * gd * 2.5) * (0.24 + 0.05 * uDrawerHover);
    }
  }

  float t = max(4.9, tRange.x);
  float maxT = min(8.2, tRange.y);
  bool hit = false;
  float minDist = 1e6;
  float minT = t;
  float hitMat = MAT_DRAWER_BODY;
  float minMat = MAT_DRAWER_BODY;

  [loop]
  for (int i = 0; i < 48; i++) {
    float3 wp = ro + rd * t;
    float2 res = mapDrawerBox(wp);
    if (res.x < minDist) {
      minDist = res.x;
      minT = t;
      minMat = res.y;
    }
    if (res.x < 0.0008) {
      hit = true;
      hitMat = res.y;
      break;
    }
    t += res.x * 0.72;
    if (t > maxT) break;
  }

  float edgeWidth = 1.2 / max(uDrawerScalePx, 60.0);
  if (!hit && minDist >= edgeWidth) {
    if (groundAlpha > 0.005) return float4(0.14, 0.09, 0.06, groundAlpha * op);
    return float4(0.0, 0.0, 0.0, 0.0);
  }

  float cov = hit ? 1.0 : (1.0 - smoothstep(0.0, edgeWidth, minDist));
  float3 wp = ro + rd * (hit ? t : minT);
  float matId = hit ? hitMat : minMat;
  float3 n = calcDrawerNormal(wp);
  float ao = calcDrawerAO(wp, n);

  float3 keyDir = normalize(float3(-0.45, 0.80, 0.45));
  float3 fillDir = normalize(float3(0.65, 0.35, 0.55));
  float wrapKey = clamp((dot(n, keyDir) + 0.25) / 1.25, 0.0, 1.0);
  float ndlFill = max(dot(n, fillDir), 0.0);
  float hemi = 0.5 + 0.5 * n.y;

  float3 albedo = float3(0.66, 0.75, 0.84);
  float gloss = 0.24;
  float specPow = 28.0;

  if (matId == MAT_DRAWER_BODY) {
    float topMask = smoothstep(0.35, 0.85, n.y);
    albedo = lerp(float3(0.56, 0.67, 0.77), float3(0.80, 0.87, 0.94), topMask * 0.85);
    gloss = 0.26;
    specPow = 32.0;
  } else if (matId == MAT_DRAWER_FRONT) {
    albedo = float3(0.75, 0.83, 0.90);
    gloss = 0.30;
    specPow = 36.0;
  } else if (matId == MAT_DRAWER_CAVITY) {
    albedo = float3(0.24, 0.30, 0.37);
    gloss = 0.06;
    specPow = 14.0;
  } else if (matId == MAT_DRAWER_HANDLE) {
    albedo = float3(0.42, 0.49, 0.56);
    gloss = 0.72;
    specPow = 54.0;
  } else if (matId == MAT_DRAWER_PAPER) {
    float3 lp = toDrawerLocal(wp);
    float sheetTint = smoothstep(0.015, 0.060, lp.z - clamp(uDrawerOpen, 0.0, 1.2) * 0.172);
    albedo = lerp(float3(0.96, 0.84, 0.68), float3(0.98, 0.94, 0.85), sheetTint);
    gloss = 0.05;
    specPow = 12.0;
  }

  float3 lighting =
    float3(1.04, 0.99, 0.92) * wrapKey * 0.72 +
    float3(0.78, 0.86, 0.96) * ndlFill * 0.24 +
    lerp(float3(0.46, 0.50, 0.56), float3(0.92, 0.95, 0.99), hemi) * 0.34;

  float3 col = albedo * lighting * ao;

  float3 hKey = normalize(keyDir - rd);
  float spec = pow(max(dot(n, hKey), 1e-5), specPow);
  col += float3(0.96, 0.98, 1.00) * spec * gloss * 0.48 * ao;

  float fresnel = pow(max(clamp(1.0 - max(dot(n, -rd), 0.0), 0.0, 1.0), 1e-5), 3.0);
  float3 rimTint = lerp(float3(0.82, 0.90, 0.98), float3(0.66, 0.94, 0.74), uDrawerHover * 0.65);
  col += rimTint * fresnel * (0.18 + 0.28 * uDrawerHover);

  if (cov < 0.999 && groundAlpha > 0.005) {
    float4 combined = blendOver(float4(col, cov), float4(0.14, 0.09, 0.06, groundAlpha));
    return float4(combined.rgb, combined.a * op);
  }
  return float4(col, cov * op);
}

cbuffer ParticleUniforms : register(b1) {
  float2 uPartPos;
  float uPartSize;
  float uPartRot;

  float3 uPartColor;
  float uPartAlpha;

  float uPartKind;     // 0=heart, 1=sparkle, 2=husk, 3=zzz, 4=shaving, 5=exhale, 6=glassImpact
  float uPartProgress; // age / maxAge
  float uPartVariant;  // particle id for shaving curl variety
  float uPartDpi;      // effScale = snap.scale * snap.dpiScale
};

float sdCapsule2D(float2 p, float2 a, float2 b) {
  float2 pa = p - a;
  float2 ba = b - a;
  float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
  return length(pa - ba * h);
}

// Signed distance to a tapered quadratic Bezier lobe / heart boundary approximation
float sdHeart2D(float2 p, float sz) {
  // Normalized coordinates matching overlay2d.ts:
  // tip at (0, +0.35*sz), cleft at (0, -0.35*sz), lobes up to -0.60*sz
  float2 q = p / max(sz, 1.0);
  q.y = -q.y; // flip so +y is top lobe
  q.y += 0.14;
  q.x = abs(q.x);
  q /= 0.62;
  float d;
  if (q.y + q.x > 1.0) {
    d = length(q - float2(0.25, 0.75)) - 0.35355339;
  } else {
    float2 a = q - float2(0.0, 1.0);
    float2 b = q - 0.5 * max(q.x + q.y, 0.0);
    float s = sign(q.x - q.y);
    d = sqrt(min(dot(a, a), dot(b, b))) * s;
  }
  return d * 0.62 * max(sz, 1.0);
}

// Exact diamond sparkle distance in pixel units
float sdSparkle2D(float2 p, float r) {
  float2 q = abs(p) / max(r, 1.0);
  // 4 concave quadratic-like arms from +/-r to 0.28*r corner pinch
  float arm = max(q.x + q.y * 2.57, q.y + q.x * 2.57) - 1.0;
  return arm * 0.38 * max(r, 1.0);
}

float4 renderHeartParticle(float2 p, float sz) {
  float d = sdHeart2D(p, sz);
  float fillA = 1.0 - smoothstep(-0.75, 0.75, d);
  float borderHalf = 0.85 * max(1.0, uPartDpi * 0.9);
  float borderA = 1.0 - smoothstep(-0.75, 0.75, abs(d) - borderHalf);
  float3 fillCol = uPartColor;
  float3 borderCol = float3(90.0 / 255.0, 54.0 / 255.0, 60.0 / 255.0);
  float4 base = float4(fillCol, fillA);
  float4 edge = float4(borderCol, borderA);
  // edge over fill in straight alpha
  float outA = edge.a + base.a * (1.0 - edge.a);
  if (outA < 1e-4) return float4(0.0, 0.0, 0.0, 0.0);
  float3 outRgb = (edge.rgb * edge.a + base.rgb * base.a * (1.0 - edge.a)) / outA;
  return float4(outRgb, outA);
}

float4 renderSparkleParticle(float2 p, float sz) {
  float r = sz * 0.45 * max(1.0, uPartDpi);
  float d = sdSparkle2D(p, r);
  float a = 1.0 - smoothstep(-0.7, 0.7, d);
  return float4(float3(1.0, 0.839, 0.439), a);
}

float4 renderHuskParticle(float2 p, float sz) {
  float2 rad = float2(sz * 0.6 * max(1.0, uPartDpi), sz * 0.3 * max(1.0, uPartDpi));
  float2 np = p / max(rad, float2(1.0, 1.0));
  float d = (length(np) - 1.0) * min(rad.x, rad.y);
  float a = 1.0 - smoothstep(-0.7, 0.7, d);
  float stripe = 0.5 + 0.5 * sin(np.x * 5.0 + np.y * 2.0);
  float3 col = lerp(float3(0.24, 0.21, 0.20), float3(0.46, 0.43, 0.40), stripe * 0.45);
  return float4(col, a);
}

float4 renderZzzParticle(float2 p, float sz) {
  // Bold geometric 'Z' matching overlay2d.ts font (800 Segoe UI)
  float hw = sz * 0.32;
  float hh = sz * 0.38;
  float strokeR = max(1.2, sz * 0.095);
  float dTop = sdCapsule2D(p, float2(-hw, -hh), float2(hw, -hh)) - strokeR;
  float dDiag = sdCapsule2D(p, float2(hw, -hh), float2(-hw, hh)) - strokeR;
  float dBot = sdCapsule2D(p, float2(-hw, hh), float2(hw, hh)) - strokeR;
  float d = min(dTop, min(dDiag, dBot));

  float outlineHalf = max(1.2, 1.45 * uPartDpi);
  float fillA = 1.0 - smoothstep(-0.75, 0.75, d);
  float outlineA = 1.0 - smoothstep(-0.75, 0.75, d - outlineHalf);
  float3 outlineCol = float3(51.0 / 255.0, 72.0 / 255.0, 92.0 / 255.0);
  float3 col = lerp(outlineCol, uPartColor, fillA);
  return float4(col, outlineA);
}

float4 renderShavingParticle(float2 p, float sz) {
  float w = sz * 1.15;
  float h = sz * 0.62;
  float v = fmod(abs(uPartVariant), 4.0);
  float freq = (v < 1.5) ? 6.4 : 4.8;
  float waveY = sin((p.x / max(w, 1.0)) * freq + v * 1.3) * h * 0.22;
  float2 q = float2(p.x / max(w * 0.54, 1.0), (p.y - waveY) / max(h * 0.44, 1.0));
  float d = (length(q) - 1.0 + 0.14 * abs(q.x * q.y)) * min(w, h) * 0.42;

  float fillA = 1.0 - smoothstep(-0.7, 0.7, d);
  float borderW = max(0.75, 0.8 * uPartDpi);
  float borderA = 1.0 - smoothstep(-0.7, 0.7, abs(d) - borderW * 0.5);
  float3 strokeCol = float3(137.0 / 255.0, 99.0 / 255.0, 53.0 / 255.0);
  float outA = max(fillA, borderA);
  if (outA < 1e-4) return float4(0.0, 0.0, 0.0, 0.0);
  float3 col = lerp(uPartColor, strokeCol, borderA);
  return float4(col, outA);
}

float4 renderExhaleParticle(float2 p, float sz) {
  float rx = max(1.0, sz * 1.18);
  float ry = max(1.0, sz * 0.88);
  float rNorm = length(p / float2(rx, ry));
  if (rNorm >= 1.0) return float4(0.0, 0.0, 0.0, 0.0);
  // Smooth radial gradient matching overlay2d.ts stops (0.75 -> 0.35 -> 0)
  float g = (rNorm < 0.55)
      ? lerp(0.75, 0.35, saturate((rNorm - 0.12) / 0.43))
      : lerp(0.35, 0.0, saturate((rNorm - 0.55) / 0.45));
  return float4(uPartColor, g);
}

float4 renderGlassImpact(float2 p, float baseR, float u, float s) {
  float fade = pow(max(1.0 - saturate(u), 0.0), 1.45);
  if (fade < 1e-3) return float4(0.0, 0.0, 0.0, 0.0);
  float r = length(p);

  // Soft radial glass sheen
  float sheenR = baseR * (0.95 + u * 1.15);
  float rn = r / max(sheenR, 1.0);
  float sheenA = 0.0;
  float3 sheenCol = float3(1.0, 1.0, 1.0);
  if (rn < 1.0) {
    if (rn < 0.48) {
      float t = saturate((rn - 0.08) / 0.40);
      sheenA = lerp(0.30 * fade, 0.14 * fade, t);
      sheenCol = lerp(float3(1.0, 1.0, 1.0), float3(0.86, 0.94, 1.0), t);
    } else {
      float t = saturate((rn - 0.48) / 0.52);
      sheenA = lerp(0.14 * fade, 0.0, t);
      sheenCol = float3(0.86, 0.94, 1.0);
    }
  }

  // Outer white shockwave ring
  float outerR = baseR * (0.62 + u * 1.48);
  float outerHalf = max(0.6, 0.5 * (1.0 - u) * 3.0 * s);
  float outerA = (1.0 - smoothstep(-0.75, 0.75, abs(r - outerR) - outerHalf)) * 0.56 * fade;

  // Inner pale ice-blue ring
  float innerR = baseR * (0.38 + u * 0.96);
  float innerHalf = max(0.5, 0.5 * (1.0 - u) * 2.0 * s);
  float innerA = (1.0 - smoothstep(-0.75, 0.75, abs(r - innerR) - innerHalf)) * 0.42 * fade;

  // Brief glass contact glint star (u < 0.48)
  float glintA = 0.0;
  if (u < 0.48) {
    float glintFade = 1.0 - u / 0.48;
    float gr = baseR * (0.28 + u * 0.25);
    float lineHalf = max(0.6, 0.8 * s);
    float dMin = 1e6;
    [unroll]
    for (int i = 0; i < 4; i++) {
      float ang = float(i) * 0.78539816 + 0.22;
      float2 dir = float2(cos(ang), sin(ang));
      dMin = min(dMin, sdCapsule2D(p, dir * (gr * 0.35), dir * gr));
    }
    glintA = (1.0 - smoothstep(-0.7, 0.7, dMin - lineHalf)) * 0.65 * glintFade;
  }

  float4 acc = float4(sheenCol, sheenA);
  acc = blendOver(float4(1.0, 1.0, 1.0, outerA), acc);
  acc = blendOver(float4(0.808, 0.918, 1.0, innerA), acc);
  if (glintA > 1e-4) {
    acc = blendOver(float4(1.0, 1.0, 1.0, glintA), acc);
  }
  return acc;
}

float4 PSHouseMain(VSOut input) : SV_Target {
  float4 outCol = renderHousePixel(input.pos.xy);
  float a = saturate(outCol.a);
  if (a < 1e-4) discard;
  outCol.rgb = pow(max(outCol.rgb, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
  return float4(outCol.rgb * a, a);
}

float4 PSHamsterMain(VSOut input) : SV_Target {
  float4 outCol = renderHamsterPixel(input.pos.xy);
  float a = saturate(outCol.a);
  if (a < 1e-4) discard;
  outCol.rgb = pow(max(outCol.rgb, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
  return float4(outCol.rgb * a, a);
}

float4 PSSeedMain(VSOut input) : SV_Target {
  float4 outCol = renderLooseSeedPixel(input.pos.xy);
  float a = saturate(outCol.a);
  if (a < 1e-4) discard;
  outCol.rgb = pow(max(outCol.rgb, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
  return float4(outCol.rgb * a, a);
}

float4 PSBallMain(VSOut input) : SV_Target {
  float4 outCol = renderBallPixel(input.pos.xy);
  float a = saturate(outCol.a);
  if (a < 1e-4) discard;
  outCol.rgb = pow(max(outCol.rgb, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
  return float4(outCol.rgb * a, a);
}

float4 PSDrawerMain(VSOut input) : SV_Target {
  float4 outCol = renderDrawerBoxPixel(input.pos.xy);
  float a = saturate(outCol.a);
  if (a < 1e-4) discard;
  outCol.rgb = pow(max(outCol.rgb, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
  return float4(outCol.rgb * a, a);
}

float4 PSParticleMain(VSOut input) : SV_Target {
  float2 d = input.pos.xy - uPartPos;
  float c = cos(-uPartRot);
  float s = sin(-uPartRot);
  float2 p = float2(d.x * c - d.y * s, d.x * s + d.y * c);

  float4 res = float4(0.0, 0.0, 0.0, 0.0);
  if (uPartKind < 0.5) {
    res = renderHeartParticle(p, uPartSize * uPartDpi);
  } else if (uPartKind < 1.5) {
    res = renderSparkleParticle(p, uPartSize);
  } else if (uPartKind < 2.5) {
    res = renderHuskParticle(p, uPartSize);
  } else if (uPartKind < 3.5) {
    res = renderZzzParticle(p, uPartSize * uPartDpi);
  } else if (uPartKind < 4.5) {
    res = renderShavingParticle(p, uPartSize * uPartDpi);
  } else if (uPartKind < 5.5) {
    res = renderExhaleParticle(p, uPartSize * uPartDpi);
  } else if (uPartKind < 6.5) {
    res = renderGlassImpact(d, max(24.0 * uPartDpi, uPartSize), uPartProgress, uPartDpi);
  } else {
    float rx = max(1.0, uPartSize * uPartDpi);
    float ry = max(1.0, uPartVariant * uPartDpi);
    float rn = length(p / float2(rx, ry));
    float sa = 1.0 - smoothstep(0.65, 1.0, rn);
    res = float4(uPartColor, sa);
  }

  float a = saturate(res.a * uPartAlpha);
  if (a < 1e-4) discard;
  return float4(res.rgb * a, a);
}

float4 PSMain(VSOut input) : SV_Target {
  float2 fragCoord = input.pos.xy;

  float4 houseCol = renderHousePixel(fragCoord);
  float4 drawerCol = renderDrawerBoxPixel(fragCoord);
  float4 ballCol = renderBallPixel(fragCoord);
  float4 seedCol = renderLooseSeedPixel(fragCoord);
  float4 hamCol = renderHamsterPixel(fragCoord);

  float4 outCol = houseCol;
  outCol = blendOver(drawerCol, outCol);
  if (uBallInFront < 0.5) {
    outCol = blendOver(ballCol, outCol);
  }
  if (uSeedInFront < 0.5) {
    outCol = blendOver(seedCol, outCol);
    outCol = blendOver(hamCol, outCol);
  } else {
    outCol = blendOver(hamCol, outCol);
    outCol = blendOver(seedCol, outCol);
  }
  if (uBallInFront >= 0.5) {
    outCol = blendOver(ballCol, outCol);
  }

  // Gentle sRGB gamma correction on RGB channels
  outCol.rgb = pow(max(outCol.rgb, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
  // Premultiply RGB by alpha for DirectComposition (DXGI_ALPHA_MODE_PREMULTIPLIED)
  float a = saturate(outCol.a);
  return float4(outCol.rgb * a, a);
}
