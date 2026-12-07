package campanel;

import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.os.Looper;
import android.util.Log;

/**
 * 后台音频播放入口（由 app_process 启动，没有 Activity）。
 *
 * MediaPlayer 的回调依赖消息循环，所以必须先 Looper.prepare()，
 * 播放开始后用 Looper.loop() 把线程挂住，否则进程会立刻退出、声音被掐断。
 *
 * 用法：
 *   app_process -Djava.class.path=/data/local/tmp/campanel/campanel.dex \
 *               /system/bin campanel.Campanel /data/local/tmp/campanel/bgm.mp3 loop
 */
public class Campanel {
    private static final String TAG = "Campanel";

    public static void main(String[] args) {
        if (args.length < 1) {
            Log.e(TAG, "缺少音频路径参数");
            return;
        }
        final String path = args[0];
        final boolean loop = args.length > 1 && "loop".equalsIgnoreCase(args[1]);

        Looper.prepare();

        final MediaPlayer player = new MediaPlayer();
        try {
            player.setAudioAttributes(new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                    .build());
            player.setDataSource(path);
            player.setLooping(loop);
            player.setOnPreparedListener(new MediaPlayer.OnPreparedListener() {
                @Override
                public void onPrepared(MediaPlayer mp) {
                    Log.i(TAG, "开始播放: " + path);
                    mp.start();
                }
            });
            player.setOnCompletionListener(new MediaPlayer.OnCompletionListener() {
                @Override
                public void onCompletion(MediaPlayer mp) {
                    Log.i(TAG, "播放结束");
                    mp.release();
                    Looper.myLooper().quitSafely();
                }
            });
            player.setOnErrorListener(new MediaPlayer.OnErrorListener() {
                @Override
                public boolean onError(MediaPlayer mp, int what, int extra) {
                    Log.e(TAG, "播放出错 what=" + what + " extra=" + extra);
                    mp.release();
                    Looper.myLooper().quitSafely();
                    return true;
                }
            });
            player.prepareAsync();
        } catch (Throwable t) {
            Log.e(TAG, "初始化失败: " + t);
            player.release();
            return;
        }

        Log.i(TAG, "进入消息循环");
        Looper.loop();
        Log.i(TAG, "退出");
    }
}
