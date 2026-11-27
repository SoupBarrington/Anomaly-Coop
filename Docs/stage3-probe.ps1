# Protocol-2 / stage-3 probe: run host on a loaded level first. No entity is spawned.
# -Version 99 -Expect protocol / -Level wrong -Expect level
# -HoldSeconds 30 keeps one peer for a separate -Expect third probe.
param(
 [string]$Address='127.0.0.1',
 [ValidateRange(1,65535)][int]$Port=5447,
 [string]$Level='l01_escape',
 [ValidateRange(0,65535)][int]$Version=2,
 [ValidateSet('Welcome','protocol','level','third','visual','taken_id')][string]$Expect='Welcome',
 [ValidateRange(0,3600)][int]$HoldSeconds=0,
 [ValidateRange(0,1024)][int]$FragmentBytes=0,
 [ValidateRange(0,10000)][int]$BurstFrames=0,
 [ValidateRange(100,30000)][int]$TimeoutMs=5000,
 [uint16[]]$OccupiedIds=@(),
 [switch]$AllOccupied,
 [switch]$RejectIds
)
$ErrorActionPreference='Stop'
function Read-U16([byte[]]$Bytes,[int]$Offset) {
 return [uint16]([int]$Bytes[$Offset] -bor ([int]$Bytes[$Offset+1] -shl 8))
}
function New-Frame([uint16]$Type,[byte[]]$Body) {
 $raw=New-Object byte[] (4+$Body.Length)
 $raw[0]=[byte]($Body.Length -band 255); $raw[1]=[byte](($Body.Length -shr 8) -band 255)
 $raw[2]=[byte]($Type -band 255); $raw[3]=[byte](($Type -shr 8) -band 255)
 [Array]::Copy($Body,0,$raw,4,$Body.Length)
 return ,$raw
}
function Write-Bytes([byte[]]$Bytes) {
 $chunk=$Bytes.Length
 if ($FragmentBytes -gt 0) { $chunk=$FragmentBytes }
 for ($offset=0; $offset -lt $Bytes.Length; $offset+=$count) {
  $count=[Math]::Min($chunk,$Bytes.Length-$offset)
  $stream.Write($Bytes,$offset,$count)
  if ($FragmentBytes -gt 0) { Start-Sleep -Milliseconds 5 }
 }
}
function Read-Exact([int]$Count,[Diagnostics.Stopwatch]$Clock) {
 $data=New-Object byte[] $Count
 $offset=0
 while ($offset -lt $Count) {
  $remaining=$TimeoutMs-[int]$Clock.ElapsedMilliseconds
  if ($remaining -le 0) { throw "Timeout: received $offset of $Count bytes" }
  $stream.ReadTimeout=$remaining
  $n=$stream.Read($data,$offset,$Count-$offset)
  if ($n -eq 0) { throw "EOF: received $offset of $Count bytes" }
  $offset+=$n
 }
 return ,$data
}
$client=New-Object Net.Sockets.TcpClient
$result=1
try {
 if ($Level.Length -gt 64 -or $Level.Contains([string][char]0)) { throw 'Invalid level name' }
 $connect=$client.BeginConnect($Address,$Port,$null,$null)
 try {
  if (-not $connect.AsyncWaitHandle.WaitOne($TimeoutMs)) { throw 'Connect timeout' }
  $client.EndConnect($connect)
 } finally { $connect.AsyncWaitHandle.Close() }
 $client.NoDelay=$true
 $stream=$client.GetStream()
 $stream.WriteTimeout=$TimeoutMs
 if ($Expect -ne 'third') {
  Write-Bytes (New-Frame 1 ([byte[]]@(($Version -band 255),(($Version -shr 8) -band 255))))
  if ($Expect -ne 'protocol') {
   $name=[Text.Encoding]::ASCII.GetBytes($Level)
   $body=New-Object byte[] (2+$name.Length+8192)
   $body[0]=[byte]$name.Length
   [Array]::Copy($name,0,$body,2,$name.Length)
   $bits=2+$name.Length
   if ($AllOccupied) { for($i=$bits; $i -lt $body.Length; $i++) { $body[$i]=255 } }
   foreach($id in (@(0,65535)+$OccupiedIds)) {
    $offset=$bits+[int][Math]::Floor($id/8)
    $body[$offset]=$body[$offset] -bor (1 -shl ($id%8))
   }
   Write-Bytes (New-Frame 2 $body)
  }
 }
 $clock=[Diagnostics.Stopwatch]::StartNew()
 $header=Read-Exact 4 $clock
 $length=Read-U16 $header 0
 $type=Read-U16 $header 2
 if ($length -gt 8258) { throw "Oversized response: $length" }
 $reply=Read-Exact $length $clock
 if ($Expect -eq 'Welcome') {
  if ($type -ne 3 -or $length -ne 14) { throw "Expected Welcome/14, received type=$type body=$length" }
  $selfId=Read-U16 $reply 0; $hostId=Read-U16 $reply 2
  $mapId=Read-U16 $reply 4; $owner=Read-U16 $reply 6; $proto=Read-U16 $reply 8
  $selfReplica=Read-U16 $reply 10; $otherReplica=Read-U16 $reply 12
  if ($selfId -eq 0 -or $hostId -eq 0 -or $selfId -eq $hostId -or $mapId -ne 1 -or $owner -ne $hostId -or $proto -ne 2) { throw 'Welcome fields violate slice-a roles' }
  if ($selfReplica -in @(0,65535) -or $otherReplica -in @(0,65535) -or $selfReplica -eq $otherReplica -or $selfReplica -in $OccupiedIds -or $otherReplica -in $OccupiedIds) { throw 'Host selected occupied or invalid replica id' }
  if ($RejectIds) {
   Write-Bytes (New-Frame 4 ([byte[]]@(5,0)))
   $client.Client.Shutdown([Net.Sockets.SocketShutdown]::Send)
   $stream.ReadTimeout=$TimeoutMs
   if ($stream.ReadByte() -ne -1) { throw 'Expected EOF after taken_id' }
   Write-Output "PASS taken_id rejection self_replica=$selfReplica replica=$otherReplica"
   $result=0
  } else {
  $ready=[byte[]]$reply[10..13]
  Write-Bytes (New-Frame 9 $ready)
  $clock.Restart()
  $ackHeader=Read-Exact 4 $clock
  if ((Read-U16 $ackHeader 0) -ne 4 -or (Read-U16 $ackHeader 2) -ne 9) { throw 'Expected IdReady/4' }
  $ack=Read-Exact 4 $clock
  if ([BitConverter]::ToString($ack) -ne [BitConverter]::ToString($ready)) { throw 'IdReady mismatch' }
  Write-Output "PASS InMap player=$selfId host=$hostId map=$mapId map_owner=$owner protocol=$proto self_replica=$selfReplica replica=$otherReplica"
  if ($BurstFrames -gt 0) {
   $burst=New-Object byte[] ($BurstFrames*4)
   for ($i=0; $i -lt $BurstFrames; $i++) { $burst[$i*4+2]=5 }
   Write-Bytes $burst
  }
  $hold=[Diagnostics.Stopwatch]::StartNew()
  while ($hold.Elapsed.TotalSeconds -lt [Math]::Max($HoldSeconds,0.25)) {
   if ($client.Client.Poll(0,[Net.Sockets.SelectMode]::SelectRead)) {
    if ($client.Available -eq 0) { throw 'Peer disconnected during hold/burst' }
    throw 'Unexpected frame during hold/burst'
   }
   Start-Sleep -Milliseconds 25
  }
  Write-Bytes (New-Frame 7 ([byte[]]@()))
  $stream.ReadTimeout=$TimeoutMs
  if ($stream.ReadByte() -ne -1) { throw 'Expected EOF after Leave' }
  Write-Output "PASS Leave hold=$HoldSeconds burst=$BurstFrames"
  }
 } else {
  $reasons=@{protocol=1;level=2;third=3;visual=4;taken_id=5}
  if ($type -ne 4 -or $length -ne 2 -or (Read-U16 $reply 0) -ne $reasons[$Expect]) { throw "Expected Refuse $Expect, received type=$type body=$length" }
  Write-Output "PASS Refuse $Expect"
 }
 $result=0
} catch { Write-Output "FAIL $($_.Exception.Message)" }
finally { $client.Close() }
exit $result
