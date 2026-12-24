#pragma once

// The OpenGL types and constants of this system. All the game calls is part of OpenGL
// 3.3, so there is nothing to look up and nothing that only some computers have.

#include <QDebug>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#include <cstddef>

#if defined(Q_OS_MACOS)
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif
