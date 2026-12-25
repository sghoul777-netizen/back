package com.example.noback;

import android.os.Binder;
import android.os.IBinder;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.util.Arrays;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/** Работает только в system_server: приложения не трогаются. */
public class Hook implements IXposedHookLoadPackage {
    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if (!"android".equals(lpparam.packageName) && !"system".equals(lpparam.packageName)) return;
        ClassLoader cl = lpparam.classLoader;
        XposedBridge.log("NoBackExit: loaded into system, sdk=" + android.os.Build.VERSION.SDK_INT);

        trace(cl, "com.android.server.wm.ActivityClientController",
                "moveActivityTaskToBack", "finishActivity", "finishActivityAffinity");
        trace(cl, "com.android.server.wm.Task", "moveTaskToBack");
        trace(cl, "com.android.server.wm.ActivityStartController", "startHomeActivity");
        trace(cl, "com.android.server.wm.WindowOrganizerController", "startTransition", "applyTransaction");
        trace(cl, "com.android.server.input.InputManagerService", "injectInputEventToTarget");

        // 1. Приложение просит систему "выйти по назад" с главного экрана
        try {
            Class<?> record = XposedHelpers.findClass("com.android.server.wm.ActivityRecord", cl);
            int n = XposedBridge.hookAllMethods(
                    XposedHelpers.findClass("com.android.server.wm.ActivityClientController", cl),
                    "onBackPressed", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        IBinder token = (IBinder) param.args[0];
                        Object r = find(record, token);
                        boolean stay = r != null ? shouldStay(r)
                                // запасной вариант: только проверка "это главный экран"
                                : (Integer) XposedHelpers.callMethod(
                                        param.thisObject, "getTaskForActivity", token, true) != -1;
                        XposedBridge.log("NoBackExit: onBackPressed " + r + " stay=" + stay);
                        if (stay) param.setResult(null);
                    } catch (Throwable t) {
                        XposedBridge.log(t);
                    }
                }
            }).size();
            XposedBridge.log("NoBackExit: onBackPressed hooks = " + n);
        } catch (Throwable t) {
            XposedBridge.log(t);
        }

        // 2. Predictive back: не даём системе самой свернуть приложение.
        // При null система отправляет приложению обычное "назад".
        try {
            int n = XposedBridge.hookAllMethods(
                    XposedHelpers.findClass("com.android.server.wm.BackNavigationController", cl),
                    "startBackNavigation", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        Object wm = XposedHelpers.getObjectField(param.thisObject, "mWindowManagerService");
                        synchronized (XposedHelpers.getObjectField(wm, "mGlobalLock")) {
                            Object root = XposedHelpers.getObjectField(wm, "mRoot");
                            Object r = XposedHelpers.callMethod(root, "getTopResumedActivity");
                            boolean stay = shouldStay(r);
                            XposedBridge.log("NoBackExit: startBackNavigation " + r + " stay=" + stay);
                            if (stay) param.setResult(null);
                        }
                    } catch (Throwable t) {
                        XposedBridge.log(t);
                    }
                }
            }).size();
            XposedBridge.log("NoBackExit: startBackNavigation hooks = " + n);
        } catch (Throwable t) {
            XposedBridge.log(t);
        }
    }

    // Временная диагностика: каким путём приложение уходит назад
    private static void trace(ClassLoader cl, String cls, String... methods) {
        for (String method : methods) {
            try {
                int n = XposedBridge.hookAllMethods(XposedHelpers.findClass(cls, cl), method, new XC_MethodHook() {
                    @Override
                    protected void beforeHookedMethod(MethodHookParam param) {
                        for (Object arg : param.args) {
                            // из нажатий интересует только "назад"
                            if (arg instanceof KeyEvent && ((KeyEvent) arg).getKeyCode() != KeyEvent.KEYCODE_BACK) return;
                            if (arg instanceof MotionEvent) return;
                        }
                        StringBuilder out = new StringBuilder("NoBackExit: TRACE " + method
                                + " uid=" + Binder.getCallingUid() + " args=" + Arrays.toString(param.args));
                        StackTraceElement[] st = new Throwable().getStackTrace();
                        for (int i = 1; i < st.length && i < 12; i++) {
                            out.append("\nNoBackExit:    at ").append(st[i]);
                        }
                        XposedBridge.log(out.toString());
                    }
                }).size();
                XposedBridge.log("NoBackExit: trace " + method + " = " + n);
            } catch (Throwable t) {
                XposedBridge.log("NoBackExit: trace " + method + " failed: " + t);
            }
        }
    }

    // Имя метода поиска отличается в разных версиях Android
    private static Object find(Class<?> record, IBinder token) {
        for (String name : new String[]{"forTokenLocked", "forToken", "isInRootTaskLocked"}) {
            try {
                return XposedHelpers.callStaticMethod(record, name, token);
            } catch (NoSuchMethodError ignored) {
            }
        }
        XposedBridge.log("NoBackExit: ActivityRecord lookup not found");
        return null;
    }

    // Главный экран приложения, открытого самим пользователем
    private static boolean shouldStay(Object r) {
        if (r == null || !(Boolean) XposedHelpers.callMethod(r, "isRootOfTask")) return false;
        String from = (String) XposedHelpers.getObjectField(r, "launchedFromPackage");
        String self = (String) XposedHelpers.getObjectField(r, "packageName");
        return from == null || from.equals(self) || from.equals("android")
                || from.equals("com.android.systemui") || from.contains("launcher");
    }
}
