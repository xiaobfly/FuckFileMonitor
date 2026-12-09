# FuckFileMonitor
FuckFileMonitor 将文件加密伪装成图片,可以通过IM工具发送图片来pass内网文件监控.(其实就是蛋疼了一下写出来的东西)

原理：
1.通过7z加密分卷压缩
2.从pic文件夹获取图片文件,将图片文件和分卷压缩包合成一个文件


加密：
1.将需要加密的东西扔进zencrypt文件夹
2.双击zencrypt.bat，按提示输入压缩密码
3.生成加密后的文件在done文件夹（成功后才会替换旧的done）

解密：
1.将收到的加密图片放进incoming文件夹
2.双击zdecrypt.bat，按提示输入压缩密码
3.解密后的文件会在zdecrypt文件夹（保留加密时的目录结构；同名文件会自动改名，不会覆盖）

目录说明：
- pic/：伪装图源
- zencrypt/：待加密输入；里面有一个demo.txt示例
- done/：加密输出
- incoming/：待解密输入
- tmp/：工作目录，每次运行前会清空
- zdecrypt/：解密输出

注意：
- 运行需要与7z.exe、7z.dll、FuckFileMonitor.exe同目录
- 密码不再写死在脚本里，运行时输入
- 图片必须按原始文件发送；IM压缩图片会破坏尾部的加密数据
- 构建：在Visual Studio开发者命令行运行build.bat，然后运行tests\roundtrip.ps1
