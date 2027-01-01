/** @file An offline, non-interactive Mermaid renderer with one outstanding draw and one pending update. */
#include "Preview/MDHarborMermaidPage.h"

#if WITH_CEF3

#include "Markdown/MDHarborMermaid.h"
#include "Misc/Base64.h"

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

namespace MDHarborMermaidPagePrivate
{
	// Only native code installs scripts. The blank page cannot fetch scripts, images, fonts or data.
	constexpr TCHAR Setup[] = TEXT(R"MDH(
(() => {
    const policy = document.createElement('meta');
    policy.httpEquiv = 'Content-Security-Policy';
    policy.content = "default-src 'none'; script-src 'none'; style-src 'unsafe-inline'; connect-src 'none'; base-uri 'none'; form-action 'none'";
    document.head.appendChild(policy);
    const style = document.createElement('style');
    style.textContent = [
        'html,body {margin:0;width:100%;height:100%;overflow:hidden;font-family:Segoe UI,sans-serif}',
        '#view {box-sizing:border-box;width:100%;height:100%;padding:12px;pointer-events:none}',
        '#view > svg {display:block;width:100%!important;height:100%!important;max-width:none!important}',
        // Use an opaque pad behind edge text so the connecting path cannot run through short CJK labels.
        '#view svg .edgeLabel rect {opacity:1!important;fill:var(--label-bg)!important;stroke:var(--label-bg)!important;stroke-width:5px!important;rx:3px}',
        '#view svg .edgeLabel text {paint-order:stroke fill;stroke:var(--label-bg);stroke-width:3px;stroke-linejoin:round}',
        '#work {position:absolute;left:-100000px;top:0;visibility:hidden}'
    ].join('\n');
    document.head.appendChild(style);
    for (const name of ['view', 'work']) {
        const panel = document.createElement('div');
        panel.id = name;
        document.body.appendChild(panel);
    }
})();
)MDH");

	// Keep the visible SVG until the latest request has completed. Mermaid uses a separate
	// scratch container so invalid source cannot insert its own error panel over the old frame.
	constexpr TCHAR Draw[] = TEXT(R"MDH(
;(() => {
    const view = document.getElementById('view');
    const work = document.getElementById('work');
    let running = false;
    let requested = 0;
    let next = null;
    let theme = '';
    /** Set Mermaid defaults while keeping author-defined class colors. */
    function palette(dark) {
        const ink = dark ? '#e7f1fc' : '#19334d';
        const border = dark ? '#639bd5' : '#4383c3';
        return {
            darkMode:dark, background:dark ? '#151b24' : '#f8fafc',
            primaryColor:dark ? '#1e3650' : '#e6f2ff', primaryTextColor:ink, primaryBorderColor:border,
            secondaryColor:dark ? '#1b3a3d' : '#e3f5f1', secondaryTextColor:ink,
            secondaryBorderColor:dark ? '#5fb2ae' : '#347c78',
            tertiaryColor:dark ? '#232d3e' : '#edf1f9', tertiaryTextColor:ink,
            lineColor:dark ? '#a0bad5' : '#526d8c', textColor:ink, nodeTextColor:ink,
            edgeLabelBackground:dark ? '#293b50' : '#e0ebf6',
            clusterBkg:dark ? '#1a2533' : '#eff4f9', clusterBorder:border,
            noteBkgColor:dark ? '#45381e' : '#fff1cc', noteTextColor:ink,
            actorTextColor:ink, signalTextColor:ink, labelTextColor:ink
        };
    }

    /** Coalesce requests and keep the current SVG visible until a newer valid result arrives. */
    async function drain() {
        if (running) return;
        running = true;
        while (next) {
            const {revision, dark, payload} = next;
            next = null;
            const report = value => { document.title = 'mdh:' + revision + ':' + value; };
            try {
                const requestedTheme = dark ? 'dark' : 'default';
                if (theme !== requestedTheme) {
                    window.mermaid.initialize({
                        startOnLoad:false, securityLevel:'strict', theme:'base', themeVariables:palette(dark),
                        suppressErrorRendering:true, maxEdges:500, htmlLabels:false,
                        flowchart:{htmlLabels:false}, fontFamily:'Segoe UI, Yu Gothic UI, Meiryo, sans-serif'
                    });
                    theme = requestedTheme;
                }
                const bytes = Uint8Array.from(atob(payload), x => x.charCodeAt(0));
                const source = new TextDecoder('utf-8').decode(bytes);
                const output = await window.mermaid.render('mdh_' + revision, source, work);
                if (requested !== revision) continue;
                const fragment = document.createElement('template');
                fragment.innerHTML = output.svg;
                const svg = fragment.content.querySelector('svg');
                if (!svg) {
                    report('invalid');
                    continue;
                }
                // Keep fragment-local references for markers, dropping active and external elements.
                svg.querySelectorAll('script,iframe,object,embed,image,form,animate,set').forEach(node => node.remove());
                for (const node of [svg, ...svg.querySelectorAll('*')]) {
                    for (const attr of Array.from(node.attributes)) {
                        if (/^on/i.test(attr.name) || (attr.localName === 'href' && !attr.value.startsWith('#')))
                            node.removeAttribute(attr.name);
                    }
                }
                svg.setAttribute('preserveAspectRatio', 'xMidYMid meet');
                const colors = palette(dark);
                document.body.style.background = colors.background;
                view.style.setProperty('--label-bg', colors.edgeLabelBackground);
                view.replaceChildren(svg);
                report('ok');
            } catch (problem) {
                if (requested === revision) report('error:' + String(problem.message || problem).replace(/\s+/g, ' ').slice(0, 1024));
            } finally {
                work.replaceChildren();
            }
        }
        running = false;
    }
    /** Ignore a stale render after the widget switches documents. */
    window.mdhCancel = () => {
        requested = 0;
        next = null;
    };
    /** Queue the latest native revision without evaluating the document as script. */
    window.mdhRender = (revision, dark, payload) => {
        requested = revision;
        next = {revision, dark, payload};
        drain();
    };
    document.title = window.mermaid ? 'mdh:ready' : 'mdh:failed';
})();
)MDH");
}

namespace MDHarborMermaidPagePrivate
{
	// Only the optional module owns an executable script. Never read the installation a second time.
	static FString Script;
}

/** Assemble the host-verified library with the local, non-navigable browser protocol. */
void FMDHarborMermaidPage::SetRuntime(FString&& Library)
{
	using namespace MDHarborMermaidPagePrivate;
	check(IsInGameThread());
	Script.Empty();
	if (Library.IsEmpty())
	{
		return;
	}
	Script.Reserve(Library.Len() + UE_ARRAY_COUNT(Setup) + UE_ARRAY_COUNT(Draw));
	Script += Setup;
	Script += Library;
	Script += Draw;
}

/** Read only the cached script that was accepted at module activation. */
const FString* FMDHarborMermaidPage::Bootstrap(FText& OutError)
{
	check(IsInGameThread());
	if (MDHarborMermaidPagePrivate::Script.IsEmpty())
	{
		OutError = LOCTEXT("BrowserUnavailable", "The editor could not load its web browser. You can still edit the diagram source.");
		return nullptr;
	}
	OutError = FText::GetEmpty();
	return &MDHarborMermaidPagePrivate::Script;
}

/** Encode one immutable render request, including the selected preview theme. */
FString FMDHarborMermaidPage::Command(uint32 Revision, bool bDark, const FString& Source)
{
	const FTCHARToUTF8 Bytes(*Source, Source.Len());
	const FString Data = FBase64::Encode(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
	return FString::Printf(TEXT("window.mdhRender(%u,%s,'%s');"), Revision, bDark ? TEXT("true") : TEXT("false"), *Data);
}

/** Ignore unrelated or stale browser messages. An empty error means a successful render. */
bool FMDHarborMermaidPage::ReadResult(const FString& Message, uint32 Revision, FText& OutError, int32* OutErrorLine)
{
	const FString Prefix = FString::Printf(TEXT("mdh:%u:"), Revision);
	if (!Message.StartsWith(Prefix, ESearchCase::CaseSensitive))
	{
		return false;
	}
	const FString Result = Message.Mid(Prefix.Len());
	int32 ErrorLine = INDEX_NONE;
	if (Result == TEXT("ok"))
	{
		OutError = FText::GetEmpty();
	}
	else if (Result == TEXT("invalid"))
	{
		OutError = LOCTEXT("InvalidSvg", "The diagram did not produce a valid preview.");
	}
	else if (Result.StartsWith(TEXT("error:")))
	{
		const FString Detail = Result.Mid(6, 1024);
		OutError = FText::Format(LOCTEXT("DrawError", "Could not draw the diagram. {0}"), FText::FromString(Detail));
		// Both "parse error on line N" and "lexical error on line N" use one-based positions.
		const int32 At = Detail.Find(TEXT("line "), ESearchCase::IgnoreCase);
		ErrorLine = 0;
		if (At != INDEX_NONE && (At == 0 || FChar::IsWhitespace(Detail[At - 1])))
		{
			for (int32 Index = At + 5; Index < Detail.Len() && FChar::IsDigit(Detail[Index]); ++Index)
			{
				ErrorLine = ErrorLine * 10 + (Detail[Index] - TEXT('0'));
				if (ErrorLine > MDHarborMermaid::MaxSourceLength)
				{
					ErrorLine = 0;
					break;
				}
			}
		}
	}
	else
	{
		return false;
	}
	if (OutErrorLine)
	{
		*OutErrorLine = ErrorLine;
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
#endif // WITH_CEF3
