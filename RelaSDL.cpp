#include <cctype>
#include <fcntl.h>
#include <iostream> // For cout and cerr
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

#define SDL_MAIN_USE_CALLBACKS 1 /* use the callbacks instead of main() */
#include "PracticalSocket.h"
#include "RelaUtiles.h"
#include "SDL.h"
#include "SDL_TTF.h"
#include "SDL_thread.h"
#include <SDL3/SDL_main.h>
#include <yaml-cpp/yaml.h>

const int kMaxWindowCount = 20;
const int kMaxTotalColumns = kMaxWindowCount * kMaxWindowCount;
const double kVelocityLimit = 0.99;
const double kBaseTimeStep = 1.0 / 100.0;
const double kTwoPi = 6.28318530717958647692;

int WindowCount = 3;
int ColumnsPerWindow = 3;
int TotalColumns = 9;

int PanWidth = 1024;
int PanHeight = 1024;
SDL_Surface *screen;

TTF_Font *fuentes[10] = {};
int baseFontSizes[10] = {};
int currentFontSizes[10] = {};
float renderScales[kMaxWindowCount] = {};
float currentRenderScale = 1.0f;

SDL_Renderer *image;
SDL_Renderer *renderers[kMaxWindowCount] = {};
SDL_Window *windows[kMaxWindowCount] = {};
SDL_WindowID windowIds[kMaxWindowCount] = {};
Uint64 focusSyncSuppressUntilTicks = 0;
SDL_WindowID focusSyncTargetWindowId = 0;

double Times[kMaxTotalColumns];
double Factors[kMaxTotalColumns];
double Velocidades[kMaxTotalColumns];
double CurrentVelocidades[kMaxTotalColumns];
double InitialTimes[kMaxTotalColumns];
bool Pause = true;
bool NextStep = false;
bool StopZero = true;
double SimulationTime = 0.0;
int SelectedGauge[kMaxWindowCount] = {};
std::vector<double> PreviousPairDistances;
bool DistancesInitialized = false;

enum class MainMode {
  A,
  B,
};

MainMode ConfigMainMode = MainMode::A;

struct AppEvent {
  std::string type;
  char column;
  double time;
  double amount;
  double wavelength;
  double phase;
  bool triggered;
  int triggeredMask;
};

std::vector<AppEvent> eventos;

/*
double Lorentz(double v)
{
        const double c = 1;
        double tc = sqrt(1-(v*v)/(c*c));
        return tc;

}
*/

static double FactorFromVelocity(double v) {
  if (v < -kVelocityLimit) {
    v = -kVelocityLimit;
  } else if (v > kVelocityLimit) {
    v = kVelocityLimit;
  }
  double num = 1.0 + v;
  double den = 1.0 - v;
  if (num < 1.0e-6) {
    num = 1.0e-6;
  }
  if (den < 1.0e-6) {
    den = 1.0e-6;
  }
  return sqrt(den / num);
}

static double VelocityFromFactor(double factor) {
  if (factor <= 0.0) {
    return 0.0;
  }
  double f2 = factor * factor;
  double den = f2 + 1.0;
  if (den <= 1.0e-12) {
    return 0.0;
  }
  double v = (1.0 - f2) / den;
  if (v < -kVelocityLimit) {
    v = -kVelocityLimit;
  } else if (v > kVelocityLimit) {
    v = kVelocityLimit;
  }
  return v;
}

static void SetWindowCount(int count) {
  if (count < 1) {
    count = 1;
  }
  if (count > kMaxWindowCount) {
    count = kMaxWindowCount;
  }
  WindowCount = count;
  ColumnsPerWindow = count;
  TotalColumns = WindowCount * ColumnsPerWindow;
}

static int FullTriggeredMask() { return (1 << WindowCount) - 1; }

static int IndexForLabel(char label) {
  char target = (char)toupper((unsigned char)label);
  if (target < 'A') {
    return -1;
  }
  int idx = target - 'A';
  if (idx < 0 || idx >= ColumnsPerWindow) {
    return -1;
  }
  return idx;
}

static char LabelForIndex(int idx) {
  if (idx < 0 || idx >= ColumnsPerWindow) {
    return '?';
  }
  return (char)('A' + idx);
}

static bool IsReferenceWindowForColumn(int windowIndex, char column) {
  if (windowIndex < 0 || windowIndex >= WindowCount) {
    return false;
  }
  char windowLabel = LabelForIndex(windowIndex);
  char target = (char)toupper((unsigned char)column);
  return windowLabel == target;
}

static bool ShouldApplyCambioForWindowColumn(int windowIndex,
                                             int targetColumnIndex,
                                             char targetColumn,
                                             int columnIndex) {
  if (windowIndex < 0 || windowIndex >= WindowCount || columnIndex < 0 ||
      columnIndex >= ColumnsPerWindow || targetColumnIndex < 0 ||
      targetColumnIndex >= ColumnsPerWindow) {
    return false;
  }

  bool isRefWindow = IsReferenceWindowForColumn(windowIndex, targetColumn);

  switch (ConfigMainMode) {
  case MainMode::A:
    return isRefWindow || (columnIndex == targetColumnIndex);
  case MainMode::B:
    if (isRefWindow) {
      return (columnIndex == targetColumnIndex);
    }
    return (columnIndex != targetColumnIndex);
  }

  return false;
}

static bool ShouldApplyWaveForWindowColumn(int windowIndex,
                                           int targetColumnIndex,
                                           char targetColumn,
                                           int columnIndex) {
  if (windowIndex < 0 || windowIndex >= WindowCount || columnIndex < 0 ||
      columnIndex >= ColumnsPerWindow || targetColumnIndex < 0 ||
      targetColumnIndex >= ColumnsPerWindow) {
    return false;
  }
  return IsReferenceWindowForColumn(windowIndex, targetColumn) ||
         (columnIndex == targetColumnIndex);
}

static void EnforceReferenceColumnsAtRest() {
  for (int w = 0; w < WindowCount; w++) {
    if (w >= ColumnsPerWindow) {
      continue;
    }
    int idx = w * ColumnsPerWindow + w;
    if (idx < 0 || idx >= TotalColumns) {
      continue;
    }
    Velocidades[idx] = 0.0;
    CurrentVelocidades[idx] = 0.0;
    Factors[idx] = 1.0;
  }
}

static char GetLabelForWindowColumn(int windowIndex, int columnIndex) {
  if (windowIndex < 0 || windowIndex >= WindowCount || columnIndex < 0 ||
      columnIndex >= ColumnsPerWindow) {
    return '?';
  }
  return LabelForIndex(columnIndex);
}

static int GetIndexForLabelInWindow(int windowIndex, char label) {
  char target = (char)toupper((unsigned char)label);
  if (windowIndex < 0 || windowIndex >= WindowCount) {
    return -1;
  }
  for (int c = 0; c < ColumnsPerWindow; c++) {
    if (GetLabelForWindowColumn(windowIndex, c) == target) {
      return windowIndex * ColumnsPerWindow + c;
    }
  }
  return -1;
}

static void ClearInitialTimes() {
  for (int i = 0; i < kMaxTotalColumns; i++) {
    InitialTimes[i] = 0.0;
  }
}

static void SetInitialTimeForLabel(char label, double initialTime) {
  char target = (char)toupper((unsigned char)label);
  for (int w = 0; w < WindowCount; w++) {
    for (int c = 0; c < ColumnsPerWindow; c++) {
      if (GetLabelForWindowColumn(w, c) == target) {
        int idx = w * ColumnsPerWindow + c;
        InitialTimes[idx] = initialTime;
      }
    }
  }
}

static bool LoadEventosFromYaml(const char *filePath) {
  try {
    YAML::Node config = YAML::LoadFile(filePath);
    SetWindowCount(3);
    StopZero = true;
    ConfigMainMode = MainMode::A;
    ClearInitialTimes();
    const YAML::Node configNode = config["config"];
    if (configNode.IsDefined() && configNode.IsMap()) {
      const YAML::Node stopZeroNode = configNode["stop_zero"];
      if (stopZeroNode.IsDefined()) {
        StopZero = stopZeroNode.as<bool>();
      }
      const YAML::Node modeNode = configNode["modo_principal"];
      if (modeNode.IsDefined()) {
        std::string modeText = modeNode.as<std::string>();
        if (!modeText.empty()) {
          char mode = (char)toupper((unsigned char)modeText[0]);
          if (mode == 'B') {
            ConfigMainMode = MainMode::B;
            SDL_Log("modo_principal=B aun usa el comportamiento de A (temporal).");
          } else {
            ConfigMainMode = MainMode::A;
            if (mode != 'A') {
              SDL_Log("modo_principal '%c' no valido. Se usa modo A.", mode);
            }
          }
        }
      }
      const char *countKeys[] = {"window_count", "particle_count", "particulas",
                                 "ventanas", "n"};
      for (const char *key : countKeys) {
        const YAML::Node countNode = configNode[key];
        if (countNode.IsDefined()) {
          SetWindowCount(countNode.as<int>());
          break;
        }
      }

      const YAML::Node initialTimeNode = configNode["tiempo_inicial"];
      if (initialTimeNode.IsDefined() && initialTimeNode.IsMap()) {
        const YAML::Node particleNode = initialTimeNode["particula"];
        const YAML::Node valueNode = initialTimeNode["valor"];
        if (particleNode.IsDefined() && valueNode.IsDefined()) {
          std::string particleText = particleNode.as<std::string>();
          if (!particleText.empty() && IndexForLabel(particleText[0]) >= 0) {
            SetInitialTimeForLabel(particleText[0], valueNode.as<double>());
          }
        }
      }

      const YAML::Node initialTimesNode = configNode["tiempos_iniciales"];
      if (initialTimesNode.IsDefined()) {
        if (initialTimesNode.IsSequence()) {
          for (const auto &entry : initialTimesNode) {
            if (!entry.IsMap()) {
              continue;
            }
            const YAML::Node particleNode = entry["particula"];
            const YAML::Node valueNode = entry["valor"];
            if (!particleNode.IsDefined() || !valueNode.IsDefined()) {
              continue;
            }
            std::string particleText = particleNode.as<std::string>();
            if (particleText.empty() || IndexForLabel(particleText[0]) < 0) {
              continue;
            }
            SetInitialTimeForLabel(particleText[0], valueNode.as<double>());
          }
        } else if (initialTimesNode.IsMap()) {
          for (const auto &entry : initialTimesNode) {
            std::string particleText = entry.first.as<std::string>();
            if (particleText.empty() || IndexForLabel(particleText[0]) < 0) {
              continue;
            }
            SetInitialTimeForLabel(particleText[0], entry.second.as<double>());
          }
        }
      }
    }
    eventos.clear();
    const YAML::Node eventosNode = config["eventos"];
    if (!eventosNode.IsDefined()) {
      return true;
    }
    if (!eventosNode.IsSequence()) {
      SDL_Log("Formato invalido en %s: 'eventos' debe ser una secuencia",
              filePath);
      return false;
    }
    for (const auto &node : eventosNode) {
      if (!node.IsMap()) {
        continue;
      }
      const YAML::Node tipoNode = node["tipo"];
      const YAML::Node columnaNode = node["columna"];
      const YAML::Node tiempoNode = node["tiempo"];
      if (!tipoNode.IsDefined() || !columnaNode.IsDefined() ||
          !tiempoNode.IsDefined()) {
        continue;
      }
      std::string type = tipoNode.as<std::string>();
      std::string col = columnaNode.as<std::string>();
      if (col.empty()) {
        continue;
      }
      char column = col[0];
      if (IndexForLabel(column) < 0) {
        continue;
      }
      double time = tiempoNode.as<double>();
      double amount = 0.0;
      double wavelength = 0.0;
      double phase = 0.0;
      if (type == "cambio") {
        const YAML::Node cantidadNode = node["cantidad"];
        if (!cantidadNode.IsDefined()) {
          continue;
        }
        amount = cantidadNode.as<double>();
      } else if (type == "onda") {
        const YAML::Node cantidadNode = node["cantidad"];
        const YAML::Node longOndaNode = node["long_onda"];
        const YAML::Node faseNode = node["fase"];
        if (!cantidadNode.IsDefined() || !longOndaNode.IsDefined() ||
            !faseNode.IsDefined()) {
          continue;
        }
        amount = fabs(cantidadNode.as<double>());
        if (amount > kVelocityLimit) {
          amount = kVelocityLimit;
        }
        wavelength = longOndaNode.as<double>();
        phase = faseNode.as<double>();
        if (wavelength <= 0.0) {
          continue;
        }
      }
      AppEvent ev{type, column, time, amount, wavelength, phase, false, 0};
      eventos.push_back(ev);
    }
    return true;
  } catch (const std::exception &ex) {
    SDL_Log("Fallo al cargar %s: %s", filePath, ex.what());
  }
  return false;
}

static void ResetEventos() {
  for (auto &ev : eventos) {
    ev.triggered = false;
    ev.triggeredMask = 0;
  }
}

static bool ColumnReached(char column, double time) {
  char target = (char)toupper((unsigned char)column);
  int w = 0;
  for (int c = 0; c < ColumnsPerWindow; c++) {
    if (GetLabelForWindowColumn(w, c) == target) {
      int idx = w * ColumnsPerWindow + c;
      if (Times[idx] >= time) {
        return true;
      }
    }
  }
  return false;
}

static bool ColumnReachedInWindow(int windowIndex, char column, double time) {
  if (windowIndex < 0 || windowIndex >= WindowCount) {
    return false;
  }
  char target = (char)toupper((unsigned char)column);
  for (int c = 0; c < ColumnsPerWindow; c++) {
    if (GetLabelForWindowColumn(windowIndex, c) == target) {
      int idx = windowIndex * ColumnsPerWindow + c;
      return Times[idx] >= time;
    }
  }
  return false;
}

static bool CheckAndUpdateDistanceSignCrossing() {
  bool crossed = false;
  int pairCount = (ColumnsPerWindow * (ColumnsPerWindow - 1)) / 2;
  if (pairCount <= 0) {
    return false;
  }
  int totalPairs = WindowCount * pairCount;
  if ((int)PreviousPairDistances.size() != totalPairs) {
    PreviousPairDistances.assign(totalPairs, 0.0);
    DistancesInitialized = false;
  }

  for (int w = 0; w < WindowCount; w++) {
    int pairIndex = 0;
    for (int c1 = 0; c1 < ColumnsPerWindow; c1++) {
      for (int c2 = c1 + 1; c2 < ColumnsPerWindow; c2++) {
        int idx1 = w * ColumnsPerWindow + c1;
        int idx2 = w * ColumnsPerWindow + c2;
        double current = Times[idx1] - Times[idx2];
        int prevIndex = w * pairCount + pairIndex;
        if (DistancesInitialized &&
            (PreviousPairDistances[prevIndex] * current) < 0.0) {
          crossed = true;
        }
        PreviousPairDistances[prevIndex] = current;
        pairIndex++;
      }
    }
  }
  DistancesInitialized = true;
  return crossed;
}

static bool LoadEventos();

static void ApplyVelocityDelta(int index, double delta) {
  Velocidades[index] += delta;
  if (Velocidades[index] < -kVelocityLimit) {
    Velocidades[index] = -kVelocityLimit;
  }
  if (Velocidades[index] > kVelocityLimit) {
    Velocidades[index] = kVelocityLimit;
  }
  CurrentVelocidades[index] = Velocidades[index];
  Factors[index] = FactorFromVelocity(Velocidades[index]);
}

static void ApplyDeltaToLabelInWindow(int windowIndex, char column,
                                      double delta) {
  if (windowIndex < 0 || windowIndex >= WindowCount) {
    return;
  }
  char target = (char)toupper((unsigned char)column);
  for (int c = 0; c < ColumnsPerWindow; c++) {
    if (GetLabelForWindowColumn(windowIndex, c) == target) {
      int idx = windowIndex * ColumnsPerWindow + c;
      ApplyVelocityDelta(idx, delta);
      break;
    }
  }
}

static void ApplyCambioForWindow(int windowIndex, char column, double amount) {
  if (windowIndex < 0 || windowIndex >= WindowCount) {
    return;
  }
  int targetColumn = IndexForLabel(column);
  if (targetColumn < 0) {
    return;
  }
  for (int c = 0; c < ColumnsPerWindow; c++) {
    int idx = windowIndex * ColumnsPerWindow + c;
    if (idx < 0 || idx >= TotalColumns) {
      continue;
    }
    if (windowIndex < ColumnsPerWindow && c == windowIndex) {
      Velocidades[idx] = 0.0;
      CurrentVelocidades[idx] = 0.0;
      Factors[idx] = 1.0;
      continue;
    }
    double delta = 0.0;
    if (ShouldApplyCambioForWindowColumn(windowIndex, targetColumn, column,
                                         c)) {
      delta = amount;
    }
    if (delta != 0.0) {
      char label = GetLabelForWindowColumn(windowIndex, c);
      ApplyDeltaToLabelInWindow(windowIndex, label, delta);
    }
  }
}

static void ApplyCambioForColumn(char column, double amount) {
  for (int w = 0; w < WindowCount; w++) {
    ApplyCambioForWindow(w, column, amount);
  }
}

static void AdjustSelectedVelocity(int windowIndex, double delta) {
  if (windowIndex < 0 || windowIndex >= WindowCount) {
    return;
  }
  char referenceColumn = LabelForIndex(windowIndex);
  if (referenceColumn == '?') {
    return;
  }
  ApplyCambioForColumn(referenceColumn, delta);
}

static void ResetState() {
  Pause = true;
  NextStep = false;
  SimulationTime = 0.0;
  PreviousPairDistances.clear();
  DistancesInitialized = false;
  for (int i = 0; i < WindowCount; i++) {
    if (i < ColumnsPerWindow) {
      SelectedGauge[i] = i;
    } else {
      SelectedGauge[i] = ColumnsPerWindow / 2;
    }
  }
  for (int i = 0; i < kMaxTotalColumns; i++) {
    Times[i] = InitialTimes[i];
    Factors[i] = 1;
    Velocidades[i] = 0.0;
    CurrentVelocidades[i] = 0.0;
  }
  for (int i = 0; i < TotalColumns; i++) {
    CurrentVelocidades[i] = Velocidades[i];
    Factors[i] = FactorFromVelocity(Velocidades[i]);
  }
  EnforceReferenceColumnsAtRest();
  ResetEventos();
}

static void quit(const char *msg) {
  SDL_Log("ERROR: %s", msg);
  SDL_Log("SDL_GetError: %s", SDL_GetError());
  exit(1);
}

static float GetRenderScale(SDL_Renderer *renderer) {
  int outW = 0;
  int outH = 0;
  SDL_GetCurrentRenderOutputSize(renderer, &outW, &outH);
  if (outW <= 0 || outH <= 0) {
    return 1.0f;
  }
  float scaleX = (float)outW / (float)PanWidth;
  float scaleY = (float)outH / (float)PanHeight;
  return (scaleX < scaleY) ? scaleX : scaleY;
}

static void UpdateFontsForScale(float scale) {
  for (int i = 0; i < 10; i++) {
    int sizePt = (int)(baseFontSizes[i] * scale + 0.5f);
    if (sizePt < 1) {
      sizePt = 1;
    }
    if (sizePt == currentFontSizes[i]) {
      continue;
    }
    if (fuentes[i] != NULL) {
      TTF_CloseFont(fuentes[i]);
      fuentes[i] = NULL;
    }
    fuentes[i] = TTF_OpenFont("Arial-Rounded-MT-Bold.ttf", sizePt);
    if (fuentes[i] == NULL) {
      printf("Fallo al abrir la fuente");
      exit(1);
    }
    TTF_SetFontStyle(fuentes[i], TTF_STYLE_NORMAL);
    currentFontSizes[i] = sizePt;
  }
}

int InitSdl() {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    quit("SDL init failed");
  }

  for (int i = 0; i < WindowCount; i++) {
    char title[64];
    sprintf(title, "Particle %c", LabelForIndex(i));
    if (!SDL_CreateWindowAndRenderer(title, PanWidth, PanHeight,
                                     SDL_WINDOW_RESIZABLE, &windows[i],
                                     &renderers[i])) {
      SDL_Log("Fallo en SDL_CreateWindowAndRenderer: %s", SDL_GetError());
      return SDL_APP_FAILURE;
    }
    SDL_SetRenderLogicalPresentation(renderers[i], PanWidth, PanHeight,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    windowIds[i] = SDL_GetWindowID(windows[i]);
    renderScales[i] = 1.0f;
  }

  if (TTF_Init() == -1) {
    printf("Fallo al inicializar SDL_TTF");
    exit(1);
  }

  double ph = (double)PanHeight;
  for (int i = 0; i < 10; i++) {
    baseFontSizes[i] = (int)(((double)i * 1.3) * (ph / 256.0)) + 1;
    currentFontSizes[i] = 0;
  }

  if (WindowCount > 0) {
    renderScales[0] = GetRenderScale(renderers[0]);
    currentRenderScale = renderScales[0];
    UpdateFontsForScale(currentRenderScale);
  }

  char StrTemp[256];
  sprintf(StrTemp, "RELA");
  SDL_SetAppMetadata(StrTemp, "1.0", StrTemp);

  srand((unsigned)GetTickCount64());
  return 0;
}

void DrawSurfText(SDL_Renderer *surf, char *Texto, int X, int Y,
                  TTF_Font *fuente, SDL_Color color) {
  SDL_Surface *surface = TTF_RenderText_Blended(
      fuente, Texto, strlen(Texto), color); // TODO: destroy surface?
  SDL_Texture *texture = SDL_CreateTextureFromSurface(
      surf,
      surface); // ! Crashed on/before? shutdown from thisline's mem alloc???
  SDL_DestroySurface(surface);

  SDL_FRect dst;

  int w, h;
  TTF_GetStringSize(fuente, Texto, strlen(Texto), &w, &h);
  float invScale =
      (currentRenderScale > 0.0f) ? (1.0f / currentRenderScale) : 1.0f;
  dst.x = X;
  dst.y = Y;
  dst.w = w * invScale;
  dst.h = h * invScale;
  SDL_RenderTexture(surf, texture, NULL, &dst);
  SDL_DestroyTexture(texture); // ? Is this safe to do here ?
}

void DrawSurfText(SDL_Renderer *surf, char *Texto, int X, int Y,
                  TTF_Font *fuente) {
  SDL_Color White = {200, 200, 200};
  DrawSurfText(surf, Texto, X, Y, fuente, White);
}

static void DrawHorizontalDoubleArrow(SDL_Renderer *surf, int x1, int x2, int y,
                                      SDL_Color color) {
  if (x2 < x1) {
    int t = x1;
    x1 = x2;
    x2 = t;
  }
  int length = x2 - x1;
  if (length < 8) {
    return;
  }
  SDL_SetRenderDrawColor(surf, color.r, color.g, color.b, SDL_ALPHA_OPAQUE);
  int head = (PanWidth / 75);
  if (head < 6) {
    head = 6;
  }
  if (head * 2 > (length - 4)) {
    head = (length - 4) / 2;
  }
  if (head < 3) {
    head = 3;
  }
  int half = head / 2;
  if (half < 2) {
    half = 2;
  }

  SDL_RenderLine(surf, x1 + head, y, x2 - head, y);
  for (int dx = 0; dx <= head; dx++) {
    int span = 1 + ((half * dx) / head);
    int xLeft = x1 + dx;
    int xRight = x2 - dx;
    SDL_RenderLine(surf, xLeft, y - span, xLeft, y + span);
    SDL_RenderLine(surf, xRight, y - span, xRight, y + span);
  }
}

void DrawGauge(SDL_Renderer *surf, double Pos, double Sep, int PosX,
               TTF_Font *fuente, bool selected) {
  char StrTemp[256];

  int w = PanWidth;
  int h = PanHeight;
  if (selected) {
    SDL_SetRenderDrawColor(surf, 255, 200, 0, SDL_ALPHA_OPAQUE);
  } else {
    SDL_SetRenderDrawColor(surf, 0, 255, 255, SDL_ALPHA_OPAQUE);
  }

  int MaxCount = (int)((h / 2) / Sep + 1);
  double Rem = Pos - (int)Pos;
  for (int i = (int)0; i < MaxCount * 1.2; i++) {
    int posy = (int)((h / 2) - (i * Sep) + (Rem * Sep));

    SDL_RenderLine(surf, PosX - 3, posy, PosX + 3, posy);

    sprintf(StrTemp, "%d", (int)Pos + i);
    DrawSurfText(surf, StrTemp, PosX + 5, posy - 5, fuente);
  }
  SDL_RenderLine(surf, PosX, 0, PosX, h);
  sprintf(StrTemp, "%f", Pos);
  DrawSurfText(surf, StrTemp, PosX, 5 * h / 6, fuente);

  SDL_SetRenderDrawColor(surf, 255, 255, 255, SDL_ALPHA_OPAQUE);
  SDL_RenderLine(surf, 0, h / 2, w, h / 2);
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
  /* SDL will clean up the window/renderer for us. */
  for (int i = 0; i < 10; i++) {
    TTF_CloseFont(fuentes[i]);
  }
  TTF_Quit();
  SDL_Quit();
}

void DrawFactorGauges(SDL_Renderer *surf, int baseIndex, int selectedIndex,
                      int windowIndex) {
  char StrTemp[256];

  int w = PanWidth;
  int h = PanHeight;

  std::vector<int> Posx(ColumnsPerWindow);
  if (ColumnsPerWindow <= 1) {
    Posx[0] = w / 2;
  } else {
    int margin = w / 5;
    if (margin < 20) {
      margin = 20;
    }
    int usable = w - (2 * margin);
    for (int i = 0; i < ColumnsPerWindow; i++) {
      Posx[i] = margin + ((usable * i) / (ColumnsPerWindow - 1));
    }
  }

  SDL_Color Red = {220, 40, 40};
  int labelY = h - (h / 8);
  std::vector<char> windowLabels(ColumnsPerWindow);
  for (int i = 0; i < ColumnsPerWindow; i++) {
    windowLabels[i] = GetLabelForWindowColumn(windowIndex, i);
  }

  for (int i = 0; i < ColumnsPerWindow; i++) {
    int idx = baseIndex + i;
    int x = Posx[i];
    DrawGauge(surf, Times[idx], 50 * Factors[idx], x, fuentes[5],
              selectedIndex == i);
    char labelText[2] = {windowLabels[i], '\0'};
    sprintf(StrTemp, "%s", labelText);
    DrawSurfText(surf, StrTemp, x, labelY, fuentes[7], Red);
    sprintf(StrTemp, "%f", Factors[idx]);
    DrawSurfText(surf, StrTemp, x, 4 * h / 6, fuentes[5]);
    sprintf(StrTemp, "v=%0.3f", CurrentVelocidades[idx]);
    DrawSurfText(surf, StrTemp, x, 4 * h / 6 + 24, fuentes[4]);
  }

  if (ColumnsPerWindow >= 2) {
    SDL_Color Green = {20, 230, 20};
    SDL_Color White = {220, 220, 220};
    int pairCount = (ColumnsPerWindow * (ColumnsPerWindow - 1)) / 2;
    int yStart = h - (h / 12);
    int yBottom = h - (h / 3);
    int yRange = yStart - yBottom;
    int pairIndex = 0;
    for (int c1 = 0; c1 < ColumnsPerWindow; c1++) {
      for (int c2 = c1 + 1; c2 < ColumnsPerWindow; c2++) {
        int idx1 = baseIndex + c1;
        int idx2 = baseIndex + c2;
        int y = yStart;
        if (pairCount > 1) {
          y = yStart - ((yRange * pairIndex) / (pairCount - 1));
        }
        double dt = fabs(Times[idx1] - Times[idx2]);
        DrawHorizontalDoubleArrow(surf, Posx[c1], Posx[c2], y, Green);
        sprintf(StrTemp, "%0.3f", dt);
        DrawSurfText(surf, StrTemp, ((Posx[c1] + Posx[c2]) / 2) - (w / 42),
                     y - (h / 48), fuentes[4], White);
        pairIndex++;
      }
    }
  }
}

void DrawScene() {
  EnforceReferenceColumnsAtRest();

  for (int i = 0; i < WindowCount; i++) {
    float newScale = GetRenderScale(renderers[i]);
    if (newScale != renderScales[i]) {
      renderScales[i] = newScale;
      currentRenderScale = newScale;
      UpdateFontsForScale(currentRenderScale);
    }
    currentRenderScale = renderScales[i];
    SDL_SetRenderDrawColor(renderers[i], 0, 0, 0, SDL_ALPHA_OPAQUE);
    SDL_RenderClear(renderers[i]);
    DrawFactorGauges(renderers[i], i * ColumnsPerWindow, SelectedGauge[i], i);
    SDL_RenderPresent(renderers[i]);
  }

  for (auto &ev : eventos) {
    if (ev.type == "pausa") {
      if (!ev.triggered && ColumnReached(ev.column, ev.time)) {
        Pause = true;
        ev.triggered = true;
      }
      continue;
    }
    if (ev.type == "cambio") {
      for (int w = 0; w < WindowCount; w++) {
        int bit = 1 << w;
        if ((ev.triggeredMask & bit) != 0) {
          continue;
        }
        if (!ColumnReachedInWindow(w, ev.column, ev.time)) {
          continue;
        }
        ApplyCambioForWindow(w, ev.column, ev.amount);
        ev.triggeredMask |= bit;
      }
      if (ev.triggeredMask == FullTriggeredMask()) {
        ev.triggered = true;
      }
      continue;
    }
    if (ev.type == "onda") {
      for (int w = 0; w < WindowCount; w++) {
        int bit = 1 << w;
        if ((ev.triggeredMask & bit) != 0) {
          continue;
        }
        if (!ColumnReachedInWindow(w, ev.column, ev.time)) {
          continue;
        }
        ev.triggeredMask |= bit;
      }
      if (ev.triggeredMask == FullTriggeredMask()) {
        ev.triggered = true;
      }
    }
  }

  EnforceReferenceColumnsAtRest();

  if ((Pause == false) || (NextStep == true)) {
    std::vector<double> ondaVelocity(TotalColumns, 0.0);
    for (auto &ev : eventos) {
      if (ev.type != "onda" || ev.wavelength <= 0.0) {
        continue;
      }

      if (ev.triggeredMask == 0) {
        continue;
      }

      double angle = (kTwoPi * SimulationTime / ev.wavelength) + ev.phase;
      double waveValue = ev.amount * sin(angle);
      int targetColumn = IndexForLabel(ev.column);
      if (targetColumn < 0) {
        continue;
      }
      for (int w = 0; w < WindowCount; w++) {
        int bit = 1 << w;
        if ((ev.triggeredMask & bit) == 0) {
          continue;
        }
        for (int c = 0; c < ColumnsPerWindow; c++) {
          int idx = w * ColumnsPerWindow + c;
          if (idx < 0 || idx >= TotalColumns) {
            continue;
          }
          if (w < ColumnsPerWindow && c == w) {
            Velocidades[idx] = 0.0;
            CurrentVelocidades[idx] = 0.0;
            Factors[idx] = 1.0;
            continue;
          }
          double waveDelta = 0.0;
          if (ShouldApplyWaveForWindowColumn(w, targetColumn, ev.column, c)) {
            waveDelta = waveValue;
          }
          ondaVelocity[idx] += waveDelta;
        }
      }
    }

    for (int i = 0; i < TotalColumns; i++) {
      double effectiveVelocity = Velocidades[i] + ondaVelocity[i];
      if (effectiveVelocity < -kVelocityLimit) {
        effectiveVelocity = -kVelocityLimit;
      } else if (effectiveVelocity > kVelocityLimit) {
        effectiveVelocity = kVelocityLimit;
      }
      CurrentVelocidades[i] = effectiveVelocity;
      Factors[i] = FactorFromVelocity(effectiveVelocity);
      Times[i] += kBaseTimeStep * (1 / Factors[i]);
    }
    EnforceReferenceColumnsAtRest();
    SimulationTime += kBaseTimeStep;
    NextStep = false;
  }

  if (StopZero && CheckAndUpdateDistanceSignCrossing()) {
    Pause = true;
    NextStep = false;
  }
}

static SDL_AppResult handle_key_event_(SDL_Scancode key_code, int windowIndex) {
  switch (key_code) {
  /* Quit. */
  case SDL_SCANCODE_ESCAPE:
  case SDL_SCANCODE_Q:
    return SDL_APP_SUCCESS;
  case SDL_SCANCODE_P:
  case SDL_SCANCODE_SPACE:
    if (Pause == false)
      Pause = true;
    else
      Pause = false;
    break;
  case SDL_SCANCODE_1:
    break;
  case SDL_SCANCODE_2:
    break;
  case SDL_SCANCODE_3:
    break;
  case SDL_SCANCODE_EQUALS:
  case SDL_SCANCODE_KP_PLUS:
    AdjustSelectedVelocity(windowIndex, 0.05);
    break;
  case SDL_SCANCODE_MINUS:
  case SDL_SCANCODE_KP_MINUS:
    AdjustSelectedVelocity(windowIndex, -0.05);
    break;
  case SDL_SCANCODE_R:
    ResetState();
    break;
  }
  return SDL_APP_CONTINUE;
}

static int FindWindowIndexById(SDL_WindowID id) {
  for (int i = 0; i < WindowCount; i++) {
    if (windowIds[i] == id) {
      return i;
    }
  }
  return -1;
}

static void RaiseAllAppWindows(int selectedIndex) {
  focusSyncTargetWindowId = 0;
  if (selectedIndex >= 0 && selectedIndex < WindowCount) {
    focusSyncTargetWindowId = windowIds[selectedIndex];
  }
  focusSyncSuppressUntilTicks = SDL_GetTicks() + 250;

  for (int i = 0; i < WindowCount; i++) {
    if (i == selectedIndex || windows[i] == NULL) {
      continue;
    }
    SDL_RaiseWindow(windows[i]);
  }
  if (selectedIndex >= 0 && selectedIndex < WindowCount &&
      windows[selectedIndex] != NULL) {
    SDL_RaiseWindow(windows[selectedIndex]);
  }
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
  switch (event->type) {
  case SDL_EVENT_QUIT:
    return SDL_APP_SUCCESS;
  case SDL_EVENT_KEY_DOWN: {
    int windowIndex = FindWindowIndexById(event->key.windowID);
    if (windowIndex < 0) {
      windowIndex = 0;
    }
    return handle_key_event_(event->key.scancode, windowIndex);
  }
  case SDL_EVENT_WINDOW_FOCUS_GAINED: {
    Uint64 now = SDL_GetTicks();
    if (now < focusSyncSuppressUntilTicks) {
      if (event->window.windowID == focusSyncTargetWindowId) {
        focusSyncTargetWindowId = 0;
      }
      break;
    }
    int windowIndex = FindWindowIndexById(event->window.windowID);
    RaiseAllAppWindows(windowIndex);
    break;
  }
  }
  return SDL_APP_CONTINUE; /* carry on with the program! */
}

SDL_AppResult SDL_AppIterate(void *appstate) {
  DrawScene();
  return SDL_APP_CONTINUE; /* carry on with the program! */
}
void pruebas() {
  double r = 10;
  double PI = 3.14159265;
  double D = (2 * PI * r) / 100.0;
  double rps = 450 / D;
  double rpm = rps * 60;

  int a = 0;
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
  // pruebas();
  unsigned short echoServPort = 1162; // First arg:  local port

  if (!LoadEventos()) {
    return SDL_APP_FAILURE;
  }
  InitSdl();
  ResetState();

  return SDL_APP_CONTINUE; /* carry on with the program! */
}
static bool LoadEventos() {
  if (LoadEventosFromYaml("config.yaml")) {
    return true;
  }
  const char *basePath = SDL_GetBasePath();
  if (basePath != NULL) {
    std::string configPath = std::string(basePath) + "config.yaml";
    if (LoadEventosFromYaml(configPath.c_str())) {
      return true;
    }
  }
  if (LoadEventosFromYaml("../config.yaml")) {
    return true;
  }
  SDL_Log("No se pudo cargar config.yaml. Cerrando la aplicacion.");
  return false;
}
