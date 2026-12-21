# 雪夜许愿树 1.1 Android 构建

在 Windows 上使用 Unreal Engine 5.8、匹配的 Android SDK/NDK 和 Java 环境。需要 Git LFS，先在源码根目录执行 `git lfs pull` 和 `git lfs fsck`，确认小猫网格不是指针文件。保留项目内的 PICOOpenXR、MobileGaussianSplatting 和本地语音资源。

用 PowerShell 从含有 SpaceProMR.uproject 的目录执行。UE_ROOT 指向本机 UE 5.8 引擎根目录。输出路径应位于仓库外。

```powershell
$out = Join-Path (Split-Path (Get-Location)) 'WishTreeRelease'
& "$env:UE_ROOT/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun "-project=$pwd/SpaceProMR.uproject" -noP4 -platform=Android -cookflavor=ASTC -clientconfig=Shipping -build -cook -stage -pak -package -archive "-archivedirectory=$out/UE" -unattended -utf8output -nocompileeditor -AdditionalCookerOptions=-ddc=InstalledNoZenLocalFallback
if ($LASTEXITCODE) { throw 'UE build failed' }
& ./Build/PrepareWishRelease.ps1 -OutputDirectory $out
```

UE 默认生成的测试签名包和 AFS 辅助包都不能作为正式交付包。第二步使用刚生成的 Shipping 原生库及内容，运行 Gradle assembleRelease，关闭调试和代码缩减，生成 WishTree-unsigned.apk。此时不得并发运行其他 UE 构建。

由持有发布签名的构建环境使用 Android SDK Build Tools 36.1.0 提供的 apksigner 签署。密钥与密码不入库。以下示例中 WISH_KEYSTORE 由签名环境设置，密码在提示时输入。

```powershell
apksigner sign --ks "$env:WISH_KEYSTORE" --ks-key-alias wishtree --out "$out/WishTree-1.1.apk" "$out/WishTree-unsigned.apk"
if ($LASTEXITCODE) { throw 'Signing failed' }
apksigner verify --verbose "$out/WishTree-1.1.apk"
if ($LASTEXITCODE) { throw 'Signature verification failed' }
aapt2 dump xmltree "$out/WishTree-1.1.apk" --file AndroidManifest.xml
```

检查包名 com.example.christmaslocalxr、versionName 1.1、versionCode 2、debuggable 为 false、handtracking 和 enable_vst 均为 1。首次运行允许空间和手势权限后，打开花环、捏取挂件、挥手亮灯、拍手进入雪景。验证离线语音许愿前需允许麦克风。正式签名与开发测试签名不同。
