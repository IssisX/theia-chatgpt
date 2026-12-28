package com.issisx.impactforge

import android.content.Context
import android.content.ClipData
import android.content.ClipboardManager
import android.os.Bundle
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalContext
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.window.layout.FoldingFeature
import androidx.window.layout.WindowInfoTracker
import androidx.window.layout.DisplayFeature
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.delay
import kotlin.math.abs
import kotlin.math.roundToInt
import kotlin.math.sqrt

private val Black = Color(0xFF000000)
private val Field = Color(0xFF14232A)
private val Accent = Color(0xFF4ED9C8)
private val Quiet = Color(0xFF9EADB4)

internal object Native {
    init { System.loadLibrary("impactforge") }
    external fun create(surface: Surface): Long
    external fun frame(handle: Long, revision: Int, angle: Float, speed: Float, ratio: Float, core: Float,
                       spin: Float, seed: Int, run: Boolean, yaw: Float, pitch: Float, zoom: Float,
                       view: Int, bare: Boolean, width: Int, height: Int, guide: Boolean): Float
    external fun read(handle: Long, output: FloatArray)
    external fun destroy(handle: Long)
}

internal data class Setup(
    val angle: Float = 42f, val speed: Float = 1.05f, val ratio: Float = .12f,
    val core: Float = .31f, val spin: Float = 0f, val seed: Int = 71
) {
    val speedMph: Int get() = (17692f * sqrt(2f * (1f + ratio) / (1f + Math.cbrt(ratio.toDouble()).toFloat())) * speed).roundToInt()
}
internal data class Control(
    val setup: Setup = Setup(), val revision: Int = 0, val running: Boolean = false,
    val view: Int = 0, val bare: Boolean = false, val aim: Boolean = false, val guide: Boolean = true
)
internal data class Reading(val values: FloatArray,val fps: Float,val worstMs: Float,val time: Float)
internal class Controller(context: Context) {
    private val preferences = context.getSharedPreferences("forge_settings", Context.MODE_PRIVATE)
    private fun read(prefix: String) = Setup(
        preferences.getFloat(prefix+"angle",42f), preferences.getFloat(prefix+"speed",1.05f),
        preferences.getFloat(prefix+"ratio",.12f), preferences.getFloat(prefix+"core",.31f),
        preferences.getFloat(prefix+"spin",0f), preferences.getInt(prefix+"seed",71)
    )
    var own = read("own_")
        private set
    var state by mutableStateOf(Control(setup=read("")))
        private set
    @Volatile var commands = state
        private set
    @Volatile var yaw = 0f
    @Volatile var pitch = 0f
    @Volatile var zoom = 6.5f
    @Volatile var clock = 0f
    @Volatile var error: String? = null
    @Volatile var ready = false
    @Volatile var reading: Reading? = null

    private fun change(next: Control) { state = next; commands = next }
    private fun save(prefix: String, s: Setup) {
        preferences.edit().putFloat(prefix+"angle",s.angle).putFloat(prefix+"speed",s.speed)
            .putFloat(prefix+"ratio",s.ratio).putFloat(prefix+"core",s.core)
            .putFloat(prefix+"spin",s.spin).putInt(prefix+"seed",s.seed).apply()
    }
    fun setup(s: Setup, custom: Boolean = true) {
        if(custom) { own=s; save("own_",s) }
        save("",s)
        change(state.copy(setup=s,revision=state.revision+1,running=false))
    }
    fun reset() { change(state.copy(revision=state.revision+1,running=false,aim=false)) }
    fun toggle() { change(state.copy(running=!state.running,aim=false)) }
    fun setView(view: Int) = change(state.copy(view=view))
    fun setBare(bare: Boolean) = change(state.copy(bare=bare))
    fun setGuide(guide: Boolean) = change(state.copy(guide=guide))
    fun setAim(aim: Boolean) = change(state.copy(aim=aim))
    fun onSurfaceLost() { ready=false; clock=0f; reading=null; change(state.copy(running=false)) }
}

private class ForgeSurface(context: Context, private val controller: Controller) : SurfaceView(context), SurfaceHolder.Callback {
    @Volatile private var active = false
    private var worker: Thread? = null
    @Volatile private var displayWidth=0
    @Volatile private var displayHeight=0
    override fun onSizeChanged(w:Int,h:Int,oldw:Int,oldh:Int) {
        super.onSizeChanged(w,h,oldw,oldh)
        displayWidth=w; displayHeight=h
    }
    private var lastX=0f
    private var lastY=0f
    private val pinch = ScaleGestureDetector(context, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
        override fun onScale(detector: ScaleGestureDetector): Boolean {
            controller.zoom=(controller.zoom/detector.scaleFactor).coerceIn(3.8f,22f)
            return true
        }
    })
    init { holder.addCallback(this); isFocusable=true; isClickable=true }
    override fun surfaceCreated(holder: SurfaceHolder) {
        val surface=holder.surface
        active=true
        worker=Thread({
            var handle=0L
            try {
                controller.error=null
                handle=Native.create(surface)
                check(handle!=0L) { "Vulkan did not create a session" }
                controller.ready=true
                val stats=FloatArray(12)
                var reportAt=System.nanoTime();var frames=0;var worst=0L;var revision=-1
                while(active) {
                    val frameAt=System.nanoTime()
                    val c=controller.commands
                    val s=c.setup
                    controller.clock=Native.frame(handle,c.revision,s.angle,s.speed,s.ratio,s.core,s.spin,s.seed,
                        c.running,controller.yaw,controller.pitch,controller.zoom,c.view,c.bare,displayWidth,displayHeight,c.guide)
                    val now=System.nanoTime();frames++;worst=maxOf(worst,now-frameAt)
                    if(c.revision!=revision||now-reportAt>=500_000_000L) {
                        Native.read(handle,stats)
                        val span=now-reportAt
                        controller.reading=Reading(stats.copyOf(),if(span>0) frames*1e9f/span else 0f,worst/1e6f,controller.clock)
                        reportAt=now;frames=0;worst=0;revision=c.revision
                    }
                }
            } catch(t: Throwable) {
                controller.error=t.message ?: t.javaClass.simpleName
            } finally {
                controller.ready=false
                if(handle!=0L) Native.destroy(handle)
            }
        },"Forge-Vulkan").also { it.start() }
    }
    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) = Unit
    override fun surfaceDestroyed(holder: SurfaceHolder) {
        active=false
        worker?.join()
        worker=null
        controller.onSurfaceLost()
    }
    override fun performClick(): Boolean { super.performClick(); return true }
    override fun onTouchEvent(e: MotionEvent): Boolean {
        pinch.onTouchEvent(e)
        when(e.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_UP -> { lastX=e.x; lastY=e.y }
            MotionEvent.ACTION_MOVE -> {
                if(!pinch.isInProgress && e.pointerCount==1) {
                    val dx=e.x-lastX; val dy=e.y-lastY
                    if(controller.state.aim && !controller.state.running) {
                        val s=controller.state.setup
                        controller.setup(s.copy(angle=(s.angle+dx*.09f).coerceIn(0f,80f)))
                    } else {
                        controller.yaw+=dx*.008f
                        controller.pitch=(controller.pitch+dy*.008f).coerceIn(-1.5f,1.5f)
                    }
                }
                lastX=e.x; lastY=e.y
            }
            MotionEvent.ACTION_UP -> performClick()
        }
        return true
    }
}

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val controller=Controller(this)
        val layouts=WindowInfoTracker.getOrCreate(this).windowLayoutInfo(this).map { it.displayFeatures }
        setContent {
            val windowInfo by layouts.collectAsState(initial=emptyList<DisplayFeature>())
            MaterialTheme(colorScheme=darkColorScheme(primary=Accent,onPrimary=Black,background=Black,onBackground=Color.White,
                surface=Field,onSurface=Color.White,surfaceVariant=Field,onSurfaceVariant=Quiet,
                secondaryContainer=Field,onSecondaryContainer=Color.White)) {
                CompositionLocalProvider(LocalContentColor provides Color.White) { ForgeScreen(controller,windowInfo) }
            }
        }
    }
}
@Composable private fun ForgeScreen(c: Controller, windowInfo: List<DisplayFeature>) {
    val state=c.state
    var expanded by remember { mutableStateOf(true) }
    var page by remember { mutableIntStateOf(0) }
    var time by remember { mutableFloatStateOf(0f) }
    var ready by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<String?>(null) }
    var reading by remember { mutableStateOf<Reading?>(null) }
    LaunchedEffect(c) {
        while(true) { time=c.clock; ready=c.ready; error=c.error; reading=c.reading; delay(250) }
    }
    LaunchedEffect(state.running) { if(state.running) expanded=false }
    val horizontalFold=windowInfo.filterIsInstance<FoldingFeature>()
        .firstOrNull { it.isSeparating && it.orientation==FoldingFeature.Orientation.HORIZONTAL }
    val density=LocalDensity.current
    Column(Modifier.fillMaxSize().background(Black).windowInsetsPadding(WindowInsets.safeDrawing)) {
        Row(Modifier.fillMaxWidth().padding(horizontal=14.dp,vertical=8.dp),verticalAlignment=Alignment.CenterVertically) {
            Text("IMPACT FORGE",color=Accent,style=MaterialTheme.typography.titleMedium,modifier=Modifier.weight(1f))
            Text(if(ready) "%.2f model h".format(time*.224f) else "Vulkan",color=Quiet,style=MaterialTheme.typography.labelMedium)
        }
        BoxWithConstraints(Modifier.weight(1f).fillMaxWidth()) {
            // Keep one AndroidView at a single composition site. Changing controls or folding must not
            // detach and recreate the simulation surface (and therefore its live GPU state).
            val wide=maxWidth>=480.dp && maxWidth>=maxHeight*.78f && horizontalFold==null
            val hingeTop=horizontalFold?.let { with(density){it.bounds.top.toDp()} }
            val hingeHeight=horizontalFold?.let { with(density){it.bounds.height().toDp()} } ?: 0.dp
            val controlsWidth=if(wide && expanded) minOf(220.dp,maxWidth*.36f) else 0.dp
            val sceneHeight=when {
                !expanded -> maxHeight
                wide -> maxHeight
                hingeTop!=null -> (hingeTop-48.dp).coerceIn(0.dp,maxHeight)
                else -> maxHeight*.66f
            }
            val sceneWidth=maxWidth-controlsWidth
            Scene(c,ready,error,Modifier.align(Alignment.TopStart).width(sceneWidth).height(sceneHeight))
            if(expanded) {
                val m=if(wide) Modifier.align(Alignment.CenterEnd).width(controlsWidth).fillMaxHeight()
                    else Modifier.align(Alignment.BottomCenter).fillMaxWidth()
                        .height((maxHeight-sceneHeight-hingeHeight).coerceAtLeast(0.dp))
                Controls(c,page,{page=it},reading,m.background(Color(0xFF080D10)))
            }
        }
        Row(Modifier.fillMaxWidth().padding(horizontal=12.dp,vertical=8.dp),horizontalArrangement=Arrangement.spacedBy(8.dp),verticalAlignment=Alignment.CenterVertically) {
            Button(onClick={c.toggle()},enabled=ready && error==null,modifier=Modifier.weight(1f).height(56.dp)) {
                Text(if(state.running) "PAUSE" else if(time>0f) "RESUME" else "START",style=MaterialTheme.typography.titleLarge)
            }
            FilledTonalButton(onClick={expanded=!expanded},modifier=Modifier.height(48.dp)) { Text(if(expanded) "Hide" else "Controls") }
            FilledTonalButton(onClick={c.reset(); expanded=true},modifier=Modifier.height(48.dp)) { Text("Reset") }
        }
    }
}
@Composable private fun Scene(c: Controller,ready: Boolean,error: String?,modifier: Modifier) {
    Box(modifier.background(Black)) {
        AndroidView(factory={ForgeSurface(it,c)},modifier=Modifier.fillMaxSize())
        if(error!=null) {
            Text("Vulkan could not run:\n"+error,color=Color(0xFFFF9D91),modifier=Modifier.align(Alignment.Center).padding(16.dp))
        } else if(!ready) {
            CircularProgressIndicator(Modifier.align(Alignment.Center).size(28.dp),color=Accent,strokeWidth=2.dp)
        }
        Text(if(c.state.aim) "Drag to change approach angle" else "Drag to orbit · Pinch to zoom",
            color=Quiet,style=MaterialTheme.typography.labelSmall,modifier=Modifier.align(Alignment.BottomCenter).padding(6.dp))
    }
}
private data class Preset(val name: String,val description: String,val setup: Setup)
private val presets=listOf(
    Preset("Grazing collision","Oblique approach, near escape speed",Setup(angle=42f)),
    Preset("Fast encounter","Glancing approach, high speed",Setup(angle=73f,speed=1.4f)),
    Preset("Direct collision","Zero angle, near escape speed",Setup(angle=0f)),
    Preset("Larger impactor","Thirty percent of Earth's mass",Setup(angle=38f,ratio=.30f))
)
@Composable private fun Controls(c: Controller,page: Int,onPage: (Int)->Unit,reading: Reading?,modifier: Modifier) {
    val state=c.state
    Column(modifier.padding(horizontal=12.dp),verticalArrangement=Arrangement.spacedBy(6.dp)) {
        Row(horizontalArrangement=Arrangement.spacedBy(6.dp)) {
            listOf("Crash","View","Data").forEachIndexed { i,label ->
                TextButton(onClick={onPage(i)},modifier=Modifier.weight(1f),colors=ButtonDefaults.textButtonColors(containerColor=if(page==i) Field else Black,contentColor=if(page==i) Accent else Quiet)) {
                    Text(label,maxLines=1)
                }
            }
        }
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState()),verticalArrangement=Arrangement.spacedBy(8.dp)) {
            if(page==0) {
                Text("Choose an approach",style=MaterialTheme.typography.titleMedium)
                Text("Moon outcomes not measured.",color=Quiet,style=MaterialTheme.typography.labelSmall)
                for(p in presets) {
                    FilledTonalButton(onClick={c.setup(p.setup,custom=false)},enabled=!state.running,modifier=Modifier.fillMaxWidth()) {
                        Column(Modifier.fillMaxWidth().padding(vertical=4.dp)) {
                            Text(p.name,style=MaterialTheme.typography.titleSmall)
                            Text(p.description,color=Quiet,style=MaterialTheme.typography.labelSmall)
                        }
                    }
                }
                FilledTonalButton(onClick={c.setup(c.own,custom=false)},enabled=!state.running,modifier=Modifier.fillMaxWidth()) { Text("My settings") }
                val s=state.setup
                Setting("Impact angle","%.0f°".format(s.angle),s.angle,0f..80f,!state.running){c.setup(s.copy(angle=it))}
                Setting("Contact speed","%,d mph".format(s.speedMph),s.speed,.95f..1.5f,!state.running){c.setup(s.copy(speed=it))}
                Setting("Impactor mass","%.0f%% of Earth".format(s.ratio*100f),s.ratio,.05f..0.30f,!state.running){c.setup(s.copy(ratio=it))}
                Setting("Core fraction","%.0f%%".format(s.core*100f),s.core,.05f..0.65f,!state.running){c.setup(s.copy(core=it))}
                Setting("Earth spin","%.2f".format(s.spin),s.spin,-.8f..0.8f,!state.running){c.setup(s.copy(spin=it))}
                FilledTonalButton(onClick={c.setAim(!state.aim)},enabled=!state.running,modifier=Modifier.fillMaxWidth()) { Text(if(state.aim) "Finish aiming" else "Drag to aim") }
                FilledTonalButton(onClick={c.setup(s.copy(seed=s.seed+1))},enabled=!state.running,modifier=Modifier.fillMaxWidth()) { Text("New seed · "+s.seed) }
                Text("2,048 particles · direct SPH baseline",color=Quiet,style=MaterialTheme.typography.labelSmall)
                Text("Thin lines show the point-mass approach, not a prediction of debris.",color=Quiet,style=MaterialTheme.typography.labelSmall)
            } else if(page==1) {
                Text("Particle views",style=MaterialTheme.typography.titleMedium)
                listOf("Shaded matter","Internal energy","Speed","Material").forEachIndexed { index,label ->
                    FilledTonalButton(onClick={c.setView(index)},modifier=Modifier.fillMaxWidth(),
                        colors=ButtonDefaults.filledTonalButtonColors(containerColor=if(state.view==index) Accent else Field,
                            contentColor=if(state.view==index) Black else Color.White)) { Text(label) }
                }
                Row(Modifier.fillMaxWidth().background(Field).padding(8.dp),verticalAlignment=Alignment.CenterVertically) {
                    Text("Bare particles",modifier=Modifier.weight(1f))
                    Switch(checked=state.bare,onCheckedChange=c::setBare)
                }
                Row(Modifier.fillMaxWidth().background(Field).padding(8.dp),verticalAlignment=Alignment.CenterVertically) {
                    Text("Approach guide",modifier=Modifier.weight(1f))
                    Switch(checked=state.guide,onCheckedChange=c::setGuide)
                }
                FilledTonalButton(onClick={c.yaw=0f;c.pitch=0f;c.zoom=6.5f},modifier=Modifier.fillMaxWidth()) { Text("Reframe") }
            } else {
                Text("Measured run",style=MaterialTheme.typography.titleMedium)
                val context=LocalContext.current
                if(reading!=null) {
                    val v=reading.values
                    fun pct(x:Float)=if(x.isFinite()) "%+.4f%%".format(x) else "Not defined"
                    val rows=listOf(
                        "Energy drift" to pct(v[0]),"Angular momentum drift" to pct(v[1]),
                        "Original body separation" to "%.3f Earth radii".format(v[2]),
                        "Original centers' radial speed" to "%+,d mph".format((v[3]*17692f).roundToInt()),
                        "Shock heat (model units)" to "%.5f".format(v[4]),"Total mass (Earth masses)" to "%.6f".format(v[5]),
                        "Rendered frames / second" to "%.1f".format(reading.fps),"Worst recent frame" to "%.1f ms".format(reading.worstMs),
                        "View pixels" to "%d × %d".format(v[6].toInt(),v[7].toInt()),
                        "Vulkan image pixels" to "%d × %d".format(v[8].toInt(),v[9].toInt()))
                    rows.forEach { (name,value) ->
                        Text(name,color=Quiet,style=MaterialTheme.typography.labelSmall)
                        Text(value,style=MaterialTheme.typography.bodyLarge)
                    }
                    FilledTonalButton(onClick={
                        val report="Impact Forge\\nModel time: "+reading.time+"\\nSetup: "+state.setup+"\\n"+rows.joinToString("\\n"){it.first+": "+it.second}
                        (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("Impact Forge report",report))
                    },modifier=Modifier.fillMaxWidth()) { Text("Copy report") }
                    Text("Negative radial speed means the original material centers are closing. After mixing they are not individual clumps.",color=Quiet,style=MaterialTheme.typography.labelSmall)
                } else Text("No completed GPU frame yet",color=Quiet)
            }
        }
    }
}
@Composable private fun Setting(label:String,value:String,current:Float,range:ClosedFloatingPointRange<Float>,enabled:Boolean,onChange:(Float)->Unit) {
    Column(Modifier.fillMaxWidth().background(Field).padding(horizontal=10.dp,vertical=6.dp)) {
        Text(label,color=Quiet,style=MaterialTheme.typography.labelMedium)
        Text(value,style=MaterialTheme.typography.titleMedium)
        Slider(value=current,onValueChange=onChange,valueRange=range,enabled=enabled)
    }
}
