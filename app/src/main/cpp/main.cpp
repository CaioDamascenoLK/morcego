// Morcego: visão noturna pro Quest, por cima do passthrough do sistema.
// O app nunca recebe a imagem das câmeras, só diz ao sistema como pintá-la.
#include <jni.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include "hud.h"
#include "maos.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "Morcego", __VA_ARGS__)

static bool ok(XrResult r, const char* onde) {
    if (XR_SUCCEEDED(r)) return true;
    LOG("FALHOU %s: %d", onde, (int)r);
    return false;
}
#define XR(x) do { if (!ok(x, #x)) return false; } while (0)

struct Morcego {
    android_app* app;
    JNIEnv* env = nullptr;
    EGLDisplay dpy = EGL_NO_DISPLAY; EGLConfig cfg = nullptr; EGLContext ctx = EGL_NO_CONTEXT; EGLSurface sup = EGL_NO_SURFACE;

    XrInstance inst = XR_NULL_HANDLE; XrSystemId sis = 0; XrSession ses = XR_NULL_HANDLE; XrSpace vista = XR_NULL_HANDLE;
    XrSwapchain sc = XR_NULL_HANDLE;
    std::vector<XrSwapchainImageOpenGLESKHR> imgs;
    std::vector<GLuint> fbos;
    bool rodando = false, sair = false, temHud = false;

    PFN_xrCreatePassthroughFB criarPt = nullptr;
    PFN_xrDestroyPassthroughFB destruirPt = nullptr;
    PFN_xrCreatePassthroughLayerFB criarCamada = nullptr;
    PFN_xrDestroyPassthroughLayerFB destruirCamada = nullptr;
    PFN_xrPassthroughLayerSetStyleFB estilo = nullptr;
    XrPassthroughFB pt = XR_NULL_HANDLE; XrPassthroughLayerFB camada = XR_NULL_HANDLE;

    XrActionSet acoes = XR_NULL_HANDLE;
    XrAction aCor, aContorno, aFita, aHud, aGatilho, aStick;

    PFN_xrCreateHandTrackerEXT criarMao = nullptr;
    PFN_xrDestroyHandTrackerEXT destruirMao = nullptr;
    PFN_xrLocateHandJointsEXT acharMao = nullptr;
    XrHandTrackerEXT mao[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    Gestos gestos;
    bool viuMaos = false;

    EstadoHud e;
    XrTime inicio = 0, anterior = 0, toque = 0, proxHud = 0, repete = 0, bateriaEm = 0;
    bool escondido = false; float reforco = 0;

    // ---------- preferências ----------
    std::string arq() { return std::string(app->activity->internalDataPath) + "/ajustes.txt"; }
    void carregar() {
        FILE* f = fopen(arq().c_str(), "r");
        int c, g, k, o, t, m = 0;
        // O sexto número só existe a partir da 0.2
        if (f && fscanf(f, "%d %d %d %d %d %d", &c, &g, &k, &o, &t, &m) >= 5) {
            e.a.cor = std::clamp(c, 0, CORES - 1); e.a.ganho = std::clamp(g, 0, 10);
            e.a.contraste = std::clamp(k, 0, 10); e.a.contorno = o; e.a.fita = t; viuMaos = m;
        } else e.ajuda = true;
        if (f) fclose(f);
    }
    void salvar() {
        if (FILE* f = fopen(arq().c_str(), "w")) {
            fprintf(f, "%d %d %d %d %d %d", e.a.cor, e.a.ganho, e.a.contraste, e.a.contorno, e.a.fita, viuMaos);
            fclose(f);
        }
    }

    int bateria() {
        // BatteryManager.getIntProperty(BATTERY_PROPERTY_CAPACITY)
        jobject act = app->activity->clazz;
        env->PushLocalFrame(8);
        jmethodID gs = env->GetMethodID(env->GetObjectClass(act), "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
        jobject bm = env->CallObjectMethod(act, gs, env->NewStringUTF("batterymanager"));
        int v = -1;
        if (bm && !env->ExceptionCheck()) v = env->CallIntMethod(bm, env->GetMethodID(env->GetObjectClass(bm), "getIntProperty", "(I)I"), 4);
        if (env->ExceptionCheck()) { env->ExceptionClear(); v = -1; }
        env->PopLocalFrame(nullptr);
        return v >= 0 && v <= 100 ? v : -1;
    }

    // ---------- início ----------
    bool egl() {
        dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(dpy, nullptr, nullptr)) return false;
        const EGLint at[] = {EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                             EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
        EGLint n = 0;
        if (!eglChooseConfig(dpy, at, &cfg, 1, &n) || n < 1) return false;
        const EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, pa[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ca);
        sup = eglCreatePbufferSurface(dpy, cfg, pa);
        return ctx != EGL_NO_CONTEXT && eglMakeCurrent(dpy, sup, sup, ctx);
    }

    template <class F> bool pegar(const char* n, F& f) {
        return ok(xrGetInstanceProcAddr(inst, n, (PFN_xrVoidFunction*)&f), n);
    }

    bool acao(XrAction& a, const char* id, const char* nome, XrActionType t) {
        XrActionCreateInfo i{XR_TYPE_ACTION_CREATE_INFO};
        i.actionType = t; strcpy(i.actionName, id); strcpy(i.localizedActionName, nome);
        XR(xrCreateAction(acoes, &i, &a));
        return true;
    }
    XrPath caminho(const char* s) { XrPath p = XR_NULL_PATH; xrStringToPath(inst, s, &p); return p; }

    bool controles() {
        XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy(si.actionSetName, "visao"); strcpy(si.localizedActionSetName, "Visao");
        XR(xrCreateActionSet(inst, &si, &acoes));
        const auto B = XR_ACTION_TYPE_BOOLEAN_INPUT;
        if (!acao(aCor, "cor", "Cor", B) || !acao(aContorno, "contorno", "Contorno", B) || !acao(aFita, "fita", "Fita", B) ||
            !acao(aHud, "hud", "Esconder HUD", B) || !acao(aGatilho, "reforco", "Reforco", XR_ACTION_TYPE_FLOAT_INPUT) ||
            !acao(aStick, "ajuste", "Ajuste", XR_ACTION_TYPE_VECTOR2F_INPUT)) return false;
        std::vector<XrActionSuggestedBinding> b = {
            {aCor, caminho("/user/hand/right/input/a/click")}, {aContorno, caminho("/user/hand/right/input/b/click")},
            {aHud, caminho("/user/hand/left/input/x/click")}, {aFita, caminho("/user/hand/left/input/y/click")},
            {aGatilho, caminho("/user/hand/right/input/trigger/value")}, {aGatilho, caminho("/user/hand/left/input/trigger/value")},
            {aStick, caminho("/user/hand/right/input/thumbstick")}, {aStick, caminho("/user/hand/left/input/thumbstick")}};
        XrInteractionProfileSuggestedBinding p{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        p.interactionProfile = caminho("/interaction_profiles/oculus/touch_controller");
        p.countSuggestedBindings = b.size(); p.suggestedBindings = b.data();
        XR(xrSuggestInteractionProfileBindings(inst, &p));
        XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        at.countActionSets = 1; at.actionSets = &acoes;
        XR(xrAttachSessionActionSets(ses, &at));
        return true;
    }

    static bool existe(const char* nome) {
        uint32_t n = 0;
        if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr))) return false;
        std::vector<XrExtensionProperties> p(n, {XR_TYPE_EXTENSION_PROPERTIES});
        if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, n, &n, p.data()))) return false;
        for (auto& x : p) if (!strcmp(x.extensionName, nome)) return true;
        return false;
    }

    // Falhar aqui não derruba o app: os controles continuam valendo
    void iniciarMaos() {
        XrSystemHandTrackingPropertiesEXT hp{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
        XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES, &hp};
        if (!ok(xrGetSystemProperties(inst, sis, &sp), "maos") || !hp.supportsHandTracking) { LOG("rastreamento de maos desligado"); return; }
        if (!pegar("xrCreateHandTrackerEXT", criarMao) || !pegar("xrDestroyHandTrackerEXT", destruirMao) || !pegar("xrLocateHandJointsEXT", acharMao)) return;
        for (int i = 0; i < 2; i++) {
            XrHandTrackerCreateInfoEXT ci{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
            ci.hand = i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT; ci.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
            if (!ok(criarMao(ses, &ci, &mao[i]), "criarMao")) mao[i] = XR_NULL_HANDLE;
        }
    }

    Mao lerMao(int i, XrTime t) {
        Mao m;
        if (!mao[i]) return m;
        XrHandTrackingAimStateFB aim{XR_TYPE_HAND_TRACKING_AIM_STATE_FB};
        XrHandJointLocationEXT j[XR_HAND_JOINT_COUNT_EXT];
        XrHandJointLocationsEXT l{XR_TYPE_HAND_JOINT_LOCATIONS_EXT, &aim};
        l.jointCount = XR_HAND_JOINT_COUNT_EXT; l.jointLocations = j;
        XrHandJointsLocateInfoEXT li{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
        // Relativo à cabeça: continua valendo no escuro, quando a posição na sala se perde
        li.baseSpace = vista; li.time = t;
        if (XR_FAILED(acharMao(mao[i], &li, &l)) || !l.isActive) return m;
        const auto& p = j[XR_HAND_JOINT_THUMB_TIP_EXT];
        m.valida = (p.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) && (aim.status & XR_HAND_TRACKING_AIM_COMPUTED_BIT_FB) &&
                   !(aim.status & XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB);
        const XrHandTrackingAimFlagsFB bits[4] = {XR_HAND_TRACKING_AIM_INDEX_PINCHING_BIT_FB, XR_HAND_TRACKING_AIM_MIDDLE_PINCHING_BIT_FB,
                                                 XR_HAND_TRACKING_AIM_RING_PINCHING_BIT_FB, XR_HAND_TRACKING_AIM_LITTLE_PINCHING_BIT_FB};
        for (int d = 0; d < 4; d++) m.dedo[d] = aim.status & bits[d];
        m.forca = aim.pinchStrengthIndex;
        m.x = p.pose.position.x; m.y = p.pose.position.y;
        return m;
    }

    bool iniciar() {
        app->activity->vm->AttachCurrentThread(&env, nullptr);
        PFN_xrInitializeLoaderKHR il = nullptr;
        XR(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction*)&il));
        XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        li.applicationVM = app->activity->vm; li.applicationContext = app->activity->clazz;
        XR(il((XrLoaderInitInfoBaseHeaderKHR*)&li));

        std::vector<const char*> ext = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME, XR_FB_PASSTHROUGH_EXTENSION_NAME};
        bool temMaos = existe(XR_EXT_HAND_TRACKING_EXTENSION_NAME) && existe(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
        if (temMaos) { ext.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME); ext.push_back(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME); }
        XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
        ai.applicationVM = app->activity->vm; ai.applicationActivity = app->activity->clazz;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO, &ai};
        strcpy(ci.applicationInfo.applicationName, "Morcego");
        ci.applicationInfo.applicationVersion = 1;
        ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34);
        ci.enabledExtensionCount = ext.size(); ci.enabledExtensionNames = ext.data();
        XR(xrCreateInstance(&ci, &inst));

        XrSystemGetInfo sg{XR_TYPE_SYSTEM_GET_INFO}; sg.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XR(xrGetSystem(inst, &sg, &sis));
        XrSystemPassthroughPropertiesFB pp{XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES_FB};
        XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES, &pp};
        XR(xrGetSystemProperties(inst, sis, &sp));
        LOG("headset: %s, passthrough: %d", sp.systemName, pp.supportsPassthrough);
        if (!pp.supportsPassthrough) return false;

        PFN_xrGetOpenGLESGraphicsRequirementsKHR req = nullptr;
        if (!pegar("xrGetOpenGLESGraphicsRequirementsKHR", req)) return false;
        XrGraphicsRequirementsOpenGLESKHR gr{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        XR(req(inst, sis, &gr));
        if (!egl()) { LOG("EGL falhou"); return false; }
        XrGraphicsBindingOpenGLESAndroidKHR gb{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
        gb.display = dpy; gb.config = cfg; gb.context = ctx;
        XrSessionCreateInfo sc1{XR_TYPE_SESSION_CREATE_INFO, &gb}; sc1.systemId = sis;
        XR(xrCreateSession(inst, &sc1, &ses));

        XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW; rs.poseInReferenceSpace.orientation.w = 1;
        XR(xrCreateReferenceSpace(ses, &rs, &vista));

        XrSwapchainCreateInfo si{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        si.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        si.format = GL_SRGB8_ALPHA8; si.sampleCount = 1; si.width = si.height = HUD_PX;
        si.faceCount = si.arraySize = si.mipCount = 1;
        XR(xrCreateSwapchain(ses, &si, &sc));
        uint32_t n = 0;
        XR(xrEnumerateSwapchainImages(sc, 0, &n, nullptr));
        imgs.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        XR(xrEnumerateSwapchainImages(sc, n, &n, (XrSwapchainImageBaseHeader*)imgs.data()));
        fbos.resize(n); glGenFramebuffers(n, fbos.data());
        for (uint32_t i = 0; i < n; i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, fbos[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, imgs[i].image, 0);
        }
        if (!hudIniciar()) { LOG("HUD falhou"); return false; }

        if (!pegar("xrCreatePassthroughFB", criarPt) || !pegar("xrDestroyPassthroughFB", destruirPt) ||
            !pegar("xrCreatePassthroughLayerFB", criarCamada) || !pegar("xrDestroyPassthroughLayerFB", destruirCamada) ||
            !pegar("xrPassthroughLayerSetStyleFB", estilo)) return false;
        XrPassthroughCreateInfoFB pc{XR_TYPE_PASSTHROUGH_CREATE_INFO_FB}; pc.flags = XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB;
        XR(criarPt(ses, &pc, &pt));
        XrPassthroughLayerCreateInfoFB lc{XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB};
        lc.passthrough = pt; lc.flags = XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB;
        lc.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
        XR(criarCamada(ses, &lc, &camada));

        if (temMaos) iniciarMaos();
        carregar();
        pintarMundo();
        return controles();
    }

    // ---------- visão ----------
    void pintarMundo() {
        XrPassthroughColorMapMonoToRgbaFB m{XR_TYPE_PASSTHROUGH_COLOR_MAP_MONO_TO_RGBA_FB};
        for (int i = 0; i < XR_PASSTHROUGH_COLOR_MAP_MONO_SIZE_FB; i++) {
            Cor c = pintar(curva(i / 255.f, e.a, reforco * 4), e.a.cor);
            m.textureColorMap[i] = {c.r, c.g, c.b, 1};
        }
        XrPassthroughStyleFB s{XR_TYPE_PASSTHROUGH_STYLE_FB, &m};
        s.textureOpacityFactor = 1;
        Cor d = destaque(e.a.cor);
        s.edgeColor = {d.r, d.g, d.b, e.a.contorno ? .85f : 0};
        ok(estilo(camada, &s), "estilo");
    }

    bool apertou(XrAction a) {
        XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = a;
        XrActionStateBoolean b{XR_TYPE_ACTION_STATE_BOOLEAN};
        return XR_SUCCEEDED(xrGetActionStateBoolean(ses, &g, &b)) && b.isActive && b.changedSinceLastSync && b.currentState;
    }

    void entrada(XrTime agora) {
        XrActiveActionSet as{acoes, XR_NULL_PATH};
        XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO}; si.countActiveActionSets = 1; si.activeActionSets = &as;
        float dt = anterior ? std::min(.1f, (agora - anterior) / 1e9f) : 0;
        anterior = agora;
        // Sem foco (menu da Meta aberto) nenhum gesto conta
        if (xrSyncActions(ses, &si) != XR_SUCCESS) { gestos = {}; return; }
        bool mudou = false;

        Mao m[2] = {lerMao(0, agora), lerMao(1, agora)};
        e.maos = m[0].valida || m[1].valida;
        if (e.maos && !viuMaos) { viuMaos = true; e.ajuda = true; proxHud = 0; salvar(); }
        auto gs = gestos.passo(m, dt, e.a);
        if (gs.cor) e.a.cor = (e.a.cor + 1) % CORES;
        if (gs.contorno) e.a.contorno = !e.a.contorno;
        if (gs.fita) e.a.fita = !e.a.fita;
        if (gs.hud) { escondido = !escondido; proxHud = 0; }
        mudou = gs.cor || gs.contorno || gs.fita || gs.ajuste;
        if (apertou(aCor)) { e.a.cor = (e.a.cor + 1) % CORES; mudou = true; }
        if (apertou(aContorno)) { e.a.contorno = !e.a.contorno; mudou = true; }
        if (apertou(aFita)) { e.a.fita = !e.a.fita; mudou = true; }
        if (apertou(aHud)) { escondido = !escondido; proxHud = 0; }

        XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = aStick;
        XrActionStateVector2f v{XR_TYPE_ACTION_STATE_VECTOR2F};
        if (XR_SUCCEEDED(xrGetActionStateVector2f(ses, &g, &v)) && v.isActive) {
            float x = v.currentState.x, y = v.currentState.y;
            if (std::max(std::fabs(x), std::fabs(y)) < .5f) repete = 0;
            else if (agora >= repete) {
                repete = agora + 180'000'000;
                int& alvo = std::fabs(y) >= std::fabs(x) ? e.a.ganho : e.a.contraste;
                float d = std::fabs(y) >= std::fabs(x) ? y : x;
                alvo = std::clamp(alvo + (d > 0 ? 1 : -1), 0, 10);
                mudou = true;
            }
        }
        g.action = aGatilho;
        XrActionStateFloat f{XR_TYPE_ACTION_STATE_FLOAT};
        float r = XR_SUCCEEDED(xrGetActionStateFloat(ses, &g, &f)) && f.isActive ? f.currentState : 0;
        r = std::round(std::max(r, gs.reforco) * 8) / 8;
        bool puxou = r != reforco;
        reforco = r;
        if (mudou) { toque = agora; proxHud = 0; e.ajuda = false; escondido = false; salvar(); }
        if (mudou || puxou) pintarMundo();
    }

    void desenharHud(XrTime agora) {
        if (agora < proxHud) return;
        // 12 vezes por segundo sobra pra um HUD e poupa bateria
        proxHud = agora + 83'000'000;
        e.tempo = (agora - inicio) / 1e9f;
        e.desdeToque = (agora - toque) / 1e9f;
        if (agora >= bateriaEm) { e.bateria = bateria(); bateriaEm = agora + 30'000'000'000; }
        time_t t = time(nullptr); tm l{}; localtime_r(&t, &l);
        e.hora = l.tm_hour; e.minuto = l.tm_min;

        uint32_t i = 0;
        XrSwapchainImageAcquireInfo ac{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        if (!ok(xrAcquireSwapchainImage(sc, &ac, &i), "acquire")) return;
        XrSwapchainImageWaitInfo w{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; w.timeout = XR_INFINITE_DURATION;
        if (ok(xrWaitSwapchainImage(sc, &w), "wait")) hudDesenhar(fbos[i], e);
        glFlush();
        XrSwapchainImageReleaseInfo re{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        temHud = ok(xrReleaseSwapchainImage(sc, &re), "release");
    }

    // ---------- laço ----------
    void quadro() {
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        if (!ok(xrWaitFrame(ses, nullptr, &fs), "xrWaitFrame") || !ok(xrBeginFrame(ses, nullptr), "xrBeginFrame")) return;
        XrTime agora = fs.predictedDisplayTime;
        if (!inicio) inicio = toque = agora;
        entrada(agora);

        XrCompositionLayerPassthroughFB p{XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB};
        p.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; p.layerHandle = camada;
        XrCompositionLayerQuad q{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* camadas[2];
        uint32_t n = 0;
        if (fs.shouldRender) {
            camadas[n++] = (XrCompositionLayerBaseHeader*)&p;
            if (!escondido) desenharHud(agora);
            if (!escondido && temHud) {
                q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                q.space = vista; q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                q.subImage.swapchain = sc; q.subImage.imageRect.extent = {HUD_PX, HUD_PX};
                q.pose.orientation.w = 1; q.pose.position.z = -2; q.size = {4, 4};
                camadas[n++] = (XrCompositionLayerBaseHeader*)&q;
            }
        }
        XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO};
        fe.displayTime = fs.predictedDisplayTime; fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        fe.layerCount = n; fe.layers = camadas;
        ok(xrEndFrame(ses, &fe), "xrEndFrame");
    }

    void eventos() {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(inst, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                auto s = ((XrEventDataSessionStateChanged*)&ev)->state;
                if (s == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO}; b.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    rodando = ok(xrBeginSession(ses, &b), "xrBeginSession");
                } else if (s == XR_SESSION_STATE_STOPPING) { rodando = false; xrEndSession(ses); }
                else if (s == XR_SESSION_STATE_EXITING || s == XR_SESSION_STATE_LOSS_PENDING) { rodando = false; sair = true; }
            } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) { rodando = false; sair = true; }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
    }

    void encerrar() {
        for (auto h : mao) if (h) destruirMao(h);
        if (camada) destruirCamada(camada);
        if (pt) destruirPt(pt);
        if (sc) xrDestroySwapchain(sc);
        if (vista) xrDestroySpace(vista);
        if (ses) xrDestroySession(ses);
        if (acoes) xrDestroyActionSet(acoes);
        if (inst) xrDestroyInstance(inst);
        if (dpy != EGL_NO_DISPLAY) {
            eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (ctx != EGL_NO_CONTEXT) eglDestroyContext(dpy, ctx);
            if (sup != EGL_NO_SURFACE) eglDestroySurface(dpy, sup);
            eglTerminate(dpy);
        }
        app->activity->vm->DetachCurrentThread();
    }
};

void android_main(android_app* app) {
    Morcego m{app};
    bool pronto = m.iniciar(), pediu = false;
    if (!pronto) LOG("Nao deu pra iniciar");
    while (!app->destroyRequested) {
        android_poll_source* src = nullptr;
        // Com a sessão rodando quem dá o ritmo é o xrWaitFrame
        if (ALooper_pollOnce(m.rodando ? 0 : 50, nullptr, nullptr, (void**)&src) >= 0 && src) src->process(app, src);
        if (pronto && !m.sair) {
            m.eventos();
            if (m.rodando) m.quadro();
        } else if (!pediu) { pediu = true; ANativeActivity_finish(app->activity); }
    }
    m.encerrar();
}
