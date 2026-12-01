#ifndef CAMERA_INCLUDE
#define CAMERA_INCLUDE

#include "dTypes.h"

struct CameraData
{
    dAlign(16) dMat4 WorldToCameraMatrix;
    dAlign(16) dMat4 CameraToWorldMatrix;
    dAlign(16) dMat4 ProjectionMatrix;
    dAlign(16) dMat4 InverseProjectionMatrix;
    dAlign(16) dMat4 ViewProjectionMatrix;
    dAlign(16) dMat4 InverseViewProjectionMatrix;
};

#endif
