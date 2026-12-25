package com.example.noback;

import android.os.IBinder;
import android.os.SystemClock;
import android.view.KeyEvent;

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

        // 0. ColorOS "quick back": свайп назад во время открытия приложения сворачивал его
        blockQuickBack(cl);

        // 3. Приложение само закрывается или сворачивается в ответ на "назад"
        blockSelfExit(cl);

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
                    lastBack = SystemClock.uptimeMillis();
                    try {
                        Object wm = XposedHelpers.getObjectField(param.thisObject, "mWindowManagerService");
                        synchronized (XposedHelpers.getObjectField(wm, "mGlobalLock")) {
                            Object root = XposedHelpers.getObjectField(wm, "mRoot");
                            Object r = XposedHelpers.callMethod(root, "getTopResumedActivity");
                            boolean stay = shouldStay(r);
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

    // Когда в последний раз начинался жест "назад"
    private static volatile long lastBack;

    private static void blockSelfExit(ClassLoader cl) {
        for (String method : new String[]{"finishActivity", "finishActivityAffinity", "moveActivityTaskToBack"}) {
            try {
                Class<?> record = XposedHelpers.findClass("com.android.server.wm.ActivityRecord", cl);
                int n = XposedBridge.hookAllMethods(
                        XposedHelpers.findClass("com.android.server.wm.ActivityClientController", cl),
                        method, new XC_MethodHook() {
                    @Override
                    protected void beforeHookedMethod(MethodHookParam param) {
                        if (SystemClock.uptimeMillis() - lastBack > 1500) return;
                        try {
                            synchronized (XposedHelpers.getObjectField(param.thisObject, "mGlobalLock")) {
                                Object r = find(record, (IBinder) param.args[0]);
                                if (!shouldStay(r)) return;
                                // только если в задаче не осталось других экранов
                                Object task = XposedHelpers.callMethod(r, "getTask");
                                if (XposedHelpers.callMethod(task, "getTopNonFinishingActivity") != r) return;
                            }
                            XposedBridge.log("NoBackExit: blocked " + method);
                            param.setResult(false);
                        } catch (Throwable t) {
                            XposedBridge.log(t);
                        }
                    }
                }).size();
                XposedBridge.log("NoBackExit: " + method + " hooks = " + n);
            } catch (Throwable t) {
                XposedBridge.log(t);
            }
        }
    }

    private static void blockQuickBack(ClassLoader cl) {
        String[] methods = {"interceptKeyEventToLauncherIfNeed", "interceptKeyEventToLauncherLocked",
                "needStartLauncherByQuickBack", "startLauncherByQuickBack"};
        for (String method : methods) {
            try {
                int n = XposedBridge.hookAllMethods(
                        XposedHelpers.findClass("com.android.server.wm.QuickBackInputPolicy", cl),
                        method, new XC_MethodHook() {
                    @Override
                    protected void beforeHookedMethod(MethodHookParam param) {
                        // кнопку "домой" и другие не трогаем
                        for (Object arg : param.args) {
                            if (arg instanceof KeyEvent
                                    && ((KeyEvent) arg).getKeyCode() != KeyEvent.KEYCODE_BACK) return;
                        }
                        param.setResult(false);
                    }
                }).size();
                XposedBridge.log("NoBackExit: " + method + " hooks = " + n);
            } catch (Throwable t) {
                XposedBridge.log(t);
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
