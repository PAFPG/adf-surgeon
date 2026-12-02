param(
    [string]$InputFile = (Join-Path $PSScriptRoot 'README.md'),
    [string]$OutputDirectory = (Join-Path (Split-Path $PSScriptRoot -Parent) 'build\docs-html')
)

$ErrorActionPreference = 'Stop'

$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$styleFile = Join-Path $PSScriptRoot 'html-style.css'
$pandocPath = (Get-Command pandoc -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source

if (-not $pandocPath -and $env:LOCALAPPDATA) {
    $userPandocPath = Join-Path $env:LOCALAPPDATA 'Pandoc\pandoc.exe'
    if (Test-Path -LiteralPath $userPandocPath -PathType Leaf) {
        $pandocPath = $userPandocPath
    } else {
        $wingetPackages = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
        $pandocPath = Get-ChildItem -LiteralPath $wingetPackages -Filter pandoc.exe -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty FullName
    }
}

if (-not $pandocPath) {
    throw 'Pandoc is required. Install it with: winget install --id JohnMacFarlane.Pandoc'
}

if (-not (Test-Path $InputFile -PathType Leaf)) {
    throw "Input Markdown file was not found: $InputFile"
}

function Get-RepositoryRelativePath([string]$Path) {
    $fullPath = (Resolve-Path $Path).Path
    if (-not $fullPath.StartsWith($repositoryRoot, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Linked Markdown file is outside the repository: $fullPath"
    }

    return $fullPath.Substring($repositoryRoot.Length).TrimStart([char[]]@('\', '/'))
}

function Get-HtmlPath([string]$MarkdownPath) {
    $relativePath = Get-RepositoryRelativePath $MarkdownPath
    return Join-Path $OutputDirectory ([IO.Path]::ChangeExtension($relativePath, '.html'))
}

function Add-CommandStyles([string]$Html) {
    return [regex]::Replace($Html, '(?s)(<pre class="bash"><code>)(.*?)(</code></pre>)', {
            param($block)
            $code = $block.Groups[2].Value
            $tokenPattern = '(?m)(?<command>^(?<executable>as)\s+(?<commandName>[a-z0-9-]+))|(?<![\w-])(?<optionString>--[a-z][a-z0-9-]*=)(?<quotedString>&quot;.*?&quot;)|(?<![\w-])(?<optionNumber>--[a-z][a-z0-9-]*=)(?<number>0x[0-9a-f]+|\d+(?:\.\d+)?)\b|(?<![\w-])(?<optionDisk>--[a-z][a-z0-9-]*=)(?<diskImage>[A-Za-z0-9_./\\-]+\.(?:adf|adz|dms|ipf|lzx|pp|gz|gzip|tgz|lha|lzh|7z|zip|rar|r00|arj|tar|iso|udf|ccd|img|cdi|bin|isz|mdf|cso|nrg))\b|(?<![\w-])(?<optionValue>--[a-z][a-z0-9-]*=)(?<value>[^\s<]+)|(?<![\w-])(?<option>--[a-z][a-z0-9-]*)|(?<![\w.-])(?<standaloneDisk>[A-Za-z0-9_./\\-]+\.(?:adf|adz|dms|ipf|lzx|pp|gz|gzip|tgz|lha|lzh|7z|zip|rar|r00|arj|tar|iso|udf|ccd|img|cdi|bin|isz|mdf|cso|nrg))\b|(?<![\w.-])(?<standaloneNumber>0x[0-9a-f]+|\d+(?:\.\d+)?)\b|(?<standaloneString>&quot;.*?&quot;)'
            $code = [regex]::Replace($code, $tokenPattern, {
                    param($token)
                    if ($token.Groups['command'].Success) {
                        return '<span class="adf-executable">' + $token.Groups['executable'].Value + '</span> <span class="adf-command">' + $token.Groups['commandName'].Value + '</span>'
                    }
                    if ($token.Groups['optionString'].Success) {
                        return '<span class="adf-option">' + $token.Groups['optionString'].Value + '</span><span class="adf-string">' + $token.Groups['quotedString'].Value + '</span>'
                    }
                    if ($token.Groups['optionNumber'].Success) {
                        return '<span class="adf-option">' + $token.Groups['optionNumber'].Value + '</span><span class="adf-number">' + $token.Groups['number'].Value + '</span>'
                    }
                    if ($token.Groups['optionDisk'].Success) {
                        return '<span class="adf-option">' + $token.Groups['optionDisk'].Value + '</span><span class="disk-image">' + $token.Groups['diskImage'].Value + '</span>'
                    }
                    if ($token.Groups['optionValue'].Success) {
                        return '<span class="adf-option">' + $token.Groups['optionValue'].Value + '</span><span class="adf-value">' + $token.Groups['value'].Value + '</span>'
                    }
                    if ($token.Groups['option'].Success) {
                        return '<span class="adf-option">' + $token.Groups['option'].Value + '</span>'
                    }
                    if ($token.Groups['standaloneDisk'].Success) {
                        return '<span class="disk-image">' + $token.Groups['standaloneDisk'].Value + '</span>'
                    }
                    if ($token.Groups['standaloneNumber'].Success) {
                        return '<span class="adf-number">' + $token.Groups['standaloneNumber'].Value + '</span>'
                    }
                    return '<span class="adf-string">' + $token.Groups['standaloneString'].Value + '</span>'
                })
            return $block.Groups[1].Value + $code + $block.Groups[3].Value
        })
}

$inputPath = (Resolve-Path $InputFile).Path
$htmlPath = Get-HtmlPath $inputPath
$resourceDirectory = Split-Path $inputPath -Parent
New-Item -ItemType Directory -Force -Path (Split-Path $htmlPath -Parent) | Out-Null

& $pandocPath $inputPath '--standalone' '--toc' '--toc-depth=3' '--syntax-highlighting=none' "--resource-path=$resourceDirectory" "--css=$styleFile" '--embed-resources' "--output=$htmlPath"
if ($LASTEXITCODE -ne 0) {
    throw "Pandoc failed while converting $inputPath"
}

$html = Add-CommandStyles (Get-Content -LiteralPath $htmlPath -Raw -Encoding UTF8)
Set-Content -LiteralPath $htmlPath -Value $html -NoNewline -Encoding UTF8
Write-Host "Generated $htmlPath"