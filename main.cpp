#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cmath>
#include <vector>

struct Vertex { float x, y, z, r, g, b; };
struct App {
  EGLDisplay display = EGL_NO_DISPLAY; EGLSurface surface = EGL_NO_SURFACE; EGLContext context = EGL_NO_CONTEXT;
  GLuint program = 0;
  float yaw = 0.7f, pitch = 0.5f, dist = 6, lx = 0, ly = 0, pinch = 0;
  int fingers = 0;
};
static std::vector<Vertex> lines, cube;

static void buildScene() {
  lines.clear(); cube.clear();
  auto line = [](float x1, float z1, float x2, float z2, float r, float g, float b) {
    lines.push_back({x1, 0, z1, r, g, b}); lines.push_back({x2, 0, z2, r, g, b});
  };
  for (int i = -10; i <= 10; i++) if (i != 0) {
    line(i, -10, i, 10, .32f, .32f, .32f); line(-10, i, 10, i, .32f, .32f, .32f);
  }
  line(-10, 0, 10, 0, 1, .25f, .35f);                 // trục X
  line(0, -10, 0, 10, .25f, .55f, 1);                 // trục Z
  lines.push_back({0, 0, 0, .55f, .85f, .1f}); lines.push_back({0, 4, 0, .55f, .85f, .1f}); // trục Y
  const float shade[6] = {.62f, .5f, .8f, .3f, .7f, .45f};
  const float q[6][2] = {{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};
  for (int face = 0; face < 6; face++) for (auto& c : q) {
    float p[3]; int axis = face / 2;
    p[axis] = face % 2 ? -.5f : .5f; p[(axis + 1) % 3] = c[0] * .5f; p[(axis + 2) % 3] = c[1] * .5f;
    float s = shade[face];
    cube.push_back({p[0], p[1] + .5f, p[2], s, s, s});
  }
}

static GLuint compile(GLenum type, const char* src) {
  GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s); return s;
}

static void start(App& a, ANativeWindow* window) {
  a.display = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(a.display, nullptr, nullptr);
  const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_DEPTH_SIZE, 16,
                         EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  EGLConfig config; EGLint count;
  eglChooseConfig(a.display, want, &config, 1, &count);
  a.surface = eglCreateWindowSurface(a.display, config, window, nullptr);
  a.context = eglCreateContext(a.display, config, EGL_NO_CONTEXT, version);
  eglMakeCurrent(a.display, a.surface, a.surface, a.context);
  const char* vs = R"(
    attribute vec3 p; attribute vec3 col; uniform vec4 cam; varying vec3 v;
    void main() {
      float cy = cos(cam.x), sy = sin(cam.x), cp = cos(cam.y), sp = sin(cam.y);
      vec3 a = vec3(cy*p.x - sy*p.z, p.y, sy*p.x + cy*p.z);
      vec3 b = vec3(a.x, cp*a.y - sp*a.z, sp*a.y + cp*a.z);
      b.z -= cam.z;
      gl_Position = vec4(b.x*1.7/cam.w, b.y*1.7, (b.z*100.1 + 20.0)/(-99.9), -b.z);
      v = col;
    })";
  const char* fs = "precision mediump float; varying vec3 v; void main(){ gl_FragColor = vec4(v, 1.0); }";
  a.program = glCreateProgram();
  glAttachShader(a.program, compile(GL_VERTEX_SHADER, vs));
  glAttachShader(a.program, compile(GL_FRAGMENT_SHADER, fs));
  glBindAttribLocation(a.program, 0, "p"); glBindAttribLocation(a.program, 1, "col");
  glLinkProgram(a.program);
}

static void stop(App& a) {
  if (a.display == EGL_NO_DISPLAY) return;
  eglMakeCurrent(a.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroyContext(a.display, a.context); eglDestroySurface(a.display, a.surface); eglTerminate(a.display);
  a.display = EGL_NO_DISPLAY;
}

static void mesh(const std::vector<Vertex>& m, GLenum mode) {
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), &m[0].x);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), &m[0].r);
  glDrawArrays(mode, 0, (GLsizei)m.size());
}

static void draw(App& a) {
  if (a.display == EGL_NO_DISPLAY) return;
  EGLint w, h;
  eglQuerySurface(a.display, a.surface, EGL_WIDTH, &w); eglQuerySurface(a.display, a.surface, EGL_HEIGHT, &h);
  glViewport(0, 0, w, h); glEnable(GL_DEPTH_TEST);
  glClearColor(.15f, .15f, .15f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glUseProgram(a.program);
  glUniform4f(glGetUniformLocation(a.program, "cam"), a.yaw, a.pitch, a.dist, (float)w / h);
  glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
  mesh(lines, GL_LINES); mesh(cube, GL_TRIANGLES);
  eglSwapBuffers(a.display, a.surface);
}

// một ngón: xoay, hai ngón: thu phóng
static int32_t onInput(android_app* app, AInputEvent* e) {
  if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
  App& a = *(App*)app->userData;
  int n = (int)AMotionEvent_getPointerCount(e), action = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK;
  float x = AMotionEvent_getX(e, 0), y = AMotionEvent_getY(e, 0);
  float p = n > 1 ? std::hypot(x - AMotionEvent_getX(e, 1), y - AMotionEvent_getY(e, 1)) : 0;
  if (action == AMOTION_EVENT_ACTION_MOVE) {
    if (n == 1 && a.fingers == 1) {
      a.yaw -= (x - a.lx) * .008f;
      a.pitch = std::fmax(-1.5f, std::fmin(1.5f, a.pitch + (y - a.ly) * .008f));
    } else if (n > 1 && a.fingers > 1 && p > 0 && a.pinch > 0) {
      a.dist = std::fmax(2.f, std::fmin(30.f, a.dist * a.pinch / p));
    }
    draw(a);
  }
  a.lx = x; a.ly = y; a.pinch = p;
  a.fingers = (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) ? 0 : n;
  return 1;
}

static void onCommand(android_app* app, int32_t cmd) {
  App& a = *(App*)app->userData;
  if (cmd == APP_CMD_INIT_WINDOW && app->window) { start(a, app->window); draw(a); }
  else if (cmd == APP_CMD_TERM_WINDOW) stop(a);
  else if (cmd == APP_CMD_WINDOW_REDRAW_NEEDED || cmd == APP_CMD_GAINED_FOCUS || cmd == APP_CMD_CONFIG_CHANGED) draw(a);
}

void android_main(android_app* app) {
  App a; buildScene();
  app->userData = &a; app->onAppCmd = onCommand; app->onInputEvent = onInput;
  while (!app->destroyRequested) {
    int events; android_poll_source* source;
    if (ALooper_pollOnce(-1, nullptr, &events, (void**)&source) >= 0 && source) source->process(app, source);
  }
  stop(a);
}
