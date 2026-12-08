#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$bytes = [IO.MemoryStream]::new()
[Console]::OpenStandardInput().CopyTo($bytes)
$payload = $bytes.ToArray()
$request = [Text.Encoding]::UTF8.GetString($payload) | ConvertFrom-Json -AsHashtable
if ([Environment]::CurrentDirectory -cne $request['workingDirectory']) { exit 3 }
if ([Environment]::GetEnvironmentVariable('CIRNET_PROVIDER_TEST_CREDENTIAL')) { exit 4 }
$digest = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($payload)).ToLowerInvariant()

switch ($request['fixtureAction']) {
    timeout { Start-Sleep -Seconds 60 }
    output { [Console]::Write('x' * 20000) }
    invalid { [Console]::Write('invalid JSON') }
    duplicate { [Console]::Write('{"schemaVersion":1,"schemaVersion":1,"contextSha256":"' + $digest + '"}') }
    claimed { [Console]::Write('{"schemaVersion":1,"contextSha256":"' + $digest + '","accepted":true}') }
    wrongDigest { $digest = '0' * 64; [Console]::Write('{"schemaVersion":1,"contextSha256":"' + $digest + '"}') }
    quota { [Console]::Error.Write('synthetic quota marker'); exit 75 }
    failed { [Console]::Error.Write('synthetic failure marker'); exit 9 }
    success { [Console]::Write('{"schemaVersion":1,"contextSha256":"' + $digest + '"}') }
    default { exit 5 }
}
