package com.example.noback;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.net.Uri;
import android.os.Bundle;
import android.window.OnBackInvokedDispatcher;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

public class Hook implements IXposedHookLoadPackage {
    // true: это главный экран приложения, открытого самим пользователем
    private static boolean shouldStay(Activity a) {
        return a.isTaskRoot() && !openedFromOtherApp(a);
    }

    private static boolean openedFromOtherApp(Activity a) {
        Uri ref = a.getReferrer();
        if (ref == null || !"android-app".equals(ref.getScheme())) return false;
        String from = ref.getHost();
        if (from == null || from.equals(a.getPackageName())
                || from.equals("com.android.systemui")
                || from.equals("com.android.launcher")) return false;
        // Сторонний лаунчер тоже не считается "другим приложением"
        Intent home = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
        ResolveInfo info = a.getPackageManager().resolveActivity(home, PackageManager.MATCH_DEFAULT_ONLY);
        return info == null || !from.equals(info.activityInfo.packageName);
    }

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if ("android".equals(lpparam.packageName)) return;

        // Старый способ обработки "назад"
        XposedHelpers.findAndHookMethod(Activity.class, "onBackPressed", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                Activity a = (Activity) param.thisObject;
                if (shouldStay(a) && a.getFragmentManager().getBackStackEntryCount() == 0) {
                    param.setResult(null); // ничего не делаем, остаёмся в приложении
                }
            }
        });

        // Новый способ (predictive back, Android 13+).
        // Регистрируемся раньше приложения, поэтому его обработчики важнее нашего.
        XposedHelpers.findAndHookMethod(Activity.class, "onCreate", Bundle.class, new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                Activity a = (Activity) param.thisObject;
                try {
                    a.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                            OnBackInvokedDispatcher.PRIORITY_DEFAULT,
                            () -> {
                                if (!shouldStay(a)) a.finishAfterTransition();
                            });
                } catch (Throwable t) {
                    XposedBridge.log(t);
                }
            }
        });
    }
}
