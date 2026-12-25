package com.example.noback;

import android.os.IBinder;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/** Работает только в system_server: приложения не трогаются. */
public class Hook implements IXposedHookLoadPackage {
    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if (!"android".equals(lpparam.packageName)) return;
        ClassLoader cl = lpparam.classLoader;

        // 1. Приложение просит систему "выйти по назад" с главного экрана
        try {
            Class<?> record = XposedHelpers.findClass("com.android.server.wm.ActivityRecord", cl);
            int n = XposedBridge.hookAllMethods(
                    XposedHelpers.findClass("com.android.server.wm.ActivityClientController", cl),
                    "onBackPressed", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        Object r = XposedHelpers.callStaticMethod(record, "forToken", (IBinder) param.args[0]);
                        if (shouldStay(r)) param.setResult(null);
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
                            if (shouldStay(r)) param.setResult(null);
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

    // Главный экран приложения, открытого самим пользователем
    private static boolean shouldStay(Object r) {
        if (r == null || !(Boolean) XposedHelpers.callMethod(r, "isRootOfTask")) return false;
        String from = (String) XposedHelpers.getObjectField(r, "launchedFromPackage");
        String self = (String) XposedHelpers.getObjectField(r, "packageName");
        return from == null || from.equals(self) || from.equals("android")
                || from.equals("com.android.systemui") || from.contains("launcher");
    }
}
