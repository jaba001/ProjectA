# PreToolUse hook: blocks Git commands that discard uncommitted work or rewrite the remote.
# PreToolUse 훅: 미커밋 작업을 버리거나 원격 이력을 덮어쓰는 Git 명령을 차단한다.
# Exit 2 blocks the call and returns stderr to Claude; exit 0 leaves the normal permission flow.
# 종료 코드 2는 호출을 막고 stderr를 Claude에게 전달하며, 0은 평소 권한 절차를 따른다.
# Guards against mistakes; it is not a security boundary (scripts and dynamic strings are not inspected).
# 실수 방지용이며 보안 경계가 아니다(스크립트 파일과 동적으로 만든 문자열은 검사하지 않는다).

$ErrorActionPreference = 'Stop'

function Get-ElementText($Element, $Variables) {
    if ($Element -is [System.Management.Automation.Language.StringConstantExpressionAst] -or
        $Element -is [System.Management.Automation.Language.ExpandableStringExpressionAst]) {
        return $Element.Value
    }
    if ($Element -is [System.Management.Automation.Language.VariableExpressionAst]) {
        $Name = $Element.VariablePath.UserPath
        if ($Variables.ContainsKey($Name)) { return $Variables[$Name] }
        return $Element.Extent.Text
    }
    if ($Element -is [System.Management.Automation.Language.ArrayLiteralAst]) {
        return $Element.Elements | ForEach-Object { Get-ElementText $_ $Variables }
    }
    return $Element.Extent.Text
}

function Get-GitViolation([string[]]$Arguments, [string]$WorkingDirectory) {
    # Skip global options such as -C <path> and -c <key=value> to find the subcommand.
    # -C <경로>, -c <키=값> 같은 전역 옵션을 건너뛰고 하위 명령을 찾는다.
    $Index = 0
    while ($Index -lt $Arguments.Count -and $Arguments[$Index].StartsWith('-')) {
        if ($Arguments[$Index] -cmatch '^(-C|-c|--git-dir|--work-tree|--namespace|--config-env|--super-prefix)$') { $Index++ }
        $Index++
    }
    if ($Index -ge $Arguments.Count) { return $null }

    $Subcommand = $Arguments[$Index]
    $Rest = @($Arguments | Select-Object -Skip ($Index + 1))
    $Separator = [array]::IndexOf($Rest, '--')
    $Options = if ($Separator -ge 0) { @($Rest | Select-Object -First $Separator) } else { $Rest }

    switch -CaseSensitive ($Subcommand) {
        'push' {
            if ($Options -cmatch '^(--force(-with-lease(=.*)?)?|--mirror|-[a-zA-Z]*f[a-zA-Z]*|\+.+)$') { return '강제 push' }
        }
        'reset' {
            if ($Options -cmatch '^--ha(r|rd)?$') { return 'reset --hard' }
        }
        'clean' {
            if (-not ($Options -cmatch '^(--dry-run|-[dfiqxX]*n[a-zA-Z]*)$')) { return 'clean' }
        }
        'checkout' {
            if ($Separator -ge 0 -or $Options -cmatch '^(--force|-[a-zA-Z]*f[a-zA-Z]*|--pathspec-from-file.*)$') { return 'checkout으로 파일 변경 버리기' }
            if (-not ($Options -cmatch '^(-b|-B|--orphan)$')) {
                foreach ($Option in $Options) {
                    if ($Option.StartsWith('-')) { continue }
                    if ($Option -match '^:' -or $Option -match '[*?]') { return 'checkout으로 파일 변경 버리기' }
                    $Path = if ([IO.Path]::IsPathRooted($Option)) { $Option } else { Join-Path $WorkingDirectory $Option }
                    if (Test-Path -LiteralPath $Path) { return 'checkout으로 파일 변경 버리기' }
                }
            }
        }
        'switch' {
            if ($Options -cmatch '^(--force|--discard-changes|-[a-zA-Z]*f[a-zA-Z]*)$') { return 'switch로 변경 버리기' }
        }
        'restore' {
            $Staged = $Options -cmatch '^(--staged|-[a-zA-Z]*S[a-zA-Z]*)$'
            $Worktree = $Options -cmatch '^(--worktree|-[a-zA-Z]*W[a-zA-Z]*)$'
            if (-not $Staged -or $Worktree) { return 'restore로 파일 변경 버리기' }
        }
        'stash' {
            if ($Rest.Count -gt 0 -and $Rest[0] -cmatch '^(drop|clear)$') { return "stash $($Rest[0])" }
        }
    }
    return $null
}

function Find-Violation([string]$Command, [string]$WorkingDirectory, [int]$Depth) {
    if ($Depth -gt 3 -or $Command -notmatch 'git') { return $null }

    # Windows PowerShell 5.1 cannot parse && and ||, which Bash calls may contain.
    # Windows PowerShell 5.1은 Bash 호출에 들어올 수 있는 &&와 ||를 구문 분석하지 못한다.
    $Tokens = $null
    $ParseErrors = $null
    $Ast = [System.Management.Automation.Language.Parser]::ParseInput(($Command -replace '&&|\|\|', ';'), [ref]$Tokens, [ref]$ParseErrors)

    $Variables = @{}
    $Sources = @{}
    foreach ($Assignment in $Ast.FindAll({ $args[0] -is [System.Management.Automation.Language.AssignmentStatementAst] }, $true)) {
        if ($Assignment.Left -isnot [System.Management.Automation.Language.VariableExpressionAst]) { continue }
        $Name = $Assignment.Left.VariablePath.UserPath
        $Sources[$Name] = $Assignment.Right.Extent.Text
        if (-not $Assignment.Right.Find({ $args[0] -is [System.Management.Automation.Language.CommandAst] }, $true)) {
            $Values = @($Assignment.Right.FindAll({ $args[0] -is [System.Management.Automation.Language.StringConstantExpressionAst] }, $true) | ForEach-Object { $_.Value })
            if ($Values.Count -gt 0) { $Variables[$Name] = $Values }
        }
    }

    foreach ($Call in $Ast.FindAll({ $args[0] -is [System.Management.Automation.Language.CommandAst] }, $true)) {
        $Head = $Call.CommandElements[0]
        $HeadText = @(Get-ElementText $Head $Variables)[0]
        $Arguments = @($Call.CommandElements | Select-Object -Skip 1 | ForEach-Object { Get-ElementText $_ $Variables })
        $StopParsing = [array]::IndexOf($Arguments, '--%')
        if ($StopParsing -ge 0) {
            $Arguments = @($Arguments | Select-Object -First $StopParsing) +
                @(($Arguments | Select-Object -Skip ($StopParsing + 1)) -split '\s+' | Where-Object { $_ })
        }

        $GitPattern = '(^|[\\/])git(\.exe|\.cmd)?$'
        $IsGit = $HeadText -match $GitPattern
        if (-not $IsGit -and $Head -is [System.Management.Automation.Language.VariableExpressionAst]) {
            $Name = $Head.VariablePath.UserPath
            $IsGit = $Name -match 'git' -or "$($Sources[$Name])" -match 'git'
        }

        $Violation = $null
        if ($IsGit) {
            $Violation = Get-GitViolation $Arguments $WorkingDirectory
        }
        elseif ($HeadText -match '^(Start-Process|saps|start)$') {
            $GitIndex = -1
            for ($i = 0; $i -lt $Arguments.Count; $i++) { if ($Arguments[$i] -match $GitPattern) { $GitIndex = $i; break } }
            if ($GitIndex -ge 0) {
                $GitArguments = @(($Arguments | Select-Object -Skip ($GitIndex + 1)) -split '\s+' |
                    Where-Object { $_ -and $_ -notmatch '^-(ArgumentList|Args|NoNewWindow|Wait|PassThru)$' })
                $Violation = Get-GitViolation $GitArguments $WorkingDirectory
            }
        }
        elseif ($HeadText -match '(^|[\\/])(cmd|powershell|pwsh|bash|sh|wsl|iex|Invoke-Expression)(\.exe)?$') {
            $Inner = ($Arguments -join ' ') -replace '^.*?(^|\s)(/c|/k|-c|-lc|-Command)\s+', ''
            $Violation = Find-Violation $Inner $WorkingDirectory ($Depth + 1)
        }
        if ($Violation) { return $Violation }
    }
    return $null
}

$Reader = New-Object IO.StreamReader([Console]::OpenStandardInput(), (New-Object Text.UTF8Encoding($false)))
$HookInput = $Reader.ReadToEnd() | ConvertFrom-Json
$WorkingDirectory = if ($HookInput.cwd) { $HookInput.cwd } else { (Get-Location).Path }

$Violation = Find-Violation ([string]$HookInput.tool_input.command) $WorkingDirectory 0
if ($Violation) {
    $Message = "차단: $Violation. 미커밋 변경이나 원격 이력을 잃을 수 있고, 이 작업 트리는 Codex와 함께 쓴다. " +
        "다른 방법으로 우회하지 말고, 꼭 필요하면 사용자에게 이유를 설명하고 직접 실행을 요청한다.`n"
    $Bytes = [Text.Encoding]::UTF8.GetBytes($Message)
    $ErrorStream = [Console]::OpenStandardError()
    $ErrorStream.Write($Bytes, 0, $Bytes.Length)
    $ErrorStream.Flush()
    exit 2
}
exit 0
