param([string]$msg)
$tcp = New-Object System.Net.Sockets.TcpClient('localhost', 9999)
$stream = $tcp.GetStream()
$writer = New-Object System.IO.StreamWriter($stream)
$writer.WriteLine($msg)
$writer.Flush()
Start-Sleep -Milliseconds 100
$tcp.Close()