// Inicializar CodeMirror (El estándar de la industria para editores web offline)
const codeTextArea = document.getElementById('codeEditor');

const editor = CodeMirror.fromTextArea(codeTextArea, {
    mode: 'htmlmixed',
    lineNumbers: true,
    theme: 'default', // Personalizado en nuestro CSS
    tabSize: 4,
    indentUnit: 4,
    lineWrapping: true
});

const previewFrame = document.getElementById('livePreview');

// Lógica de Live Preview (Live Reload)
function updatePreview() {
    const code = editor.getValue();
    const iframeDoc = previewFrame.contentDocument || previewFrame.contentWindow.document;
    
    iframeDoc.open();
    iframeDoc.write(code);
    iframeDoc.close();
}

// Escuchar cambios en CodeMirror con un pequeño delay
let timeout;
editor.on('change', () => {
    clearTimeout(timeout);
    timeout = setTimeout(updatePreview, 300);
});

// Render inicial
updatePreview();


// --- Lógica del Gutter Resizable (Split Horizontal) ---
const gutterH = document.getElementById('gutter-h');
const designView = document.querySelector('.design-view');
const codeView = document.querySelector('.code-view');
const mainEditor = document.querySelector('.main-editor');

let isDragging = false;

gutterH.addEventListener('mousedown', (e) => {
    isDragging = true;
    document.body.style.cursor = 'row-resize';
    previewFrame.style.pointerEvents = 'none'; // Evitar que el iframe capture el ratón
});

document.addEventListener('mousemove', (e) => {
    if (!isDragging) return;
    
    const editorRect = mainEditor.getBoundingClientRect();
    const newDesignHeight = e.clientY - editorRect.top;
    
    const totalHeight = editorRect.height;
    
    // Limitar tamaño (mínimo 100px para cada lado)
    if (newDesignHeight > 100 && (totalHeight - newDesignHeight) > 100) {
        designView.style.height = `${newDesignHeight}px`;
        designView.style.flexGrow = '0';
        codeView.style.height = `${totalHeight - newDesignHeight - gutterH.offsetHeight}px`;
        editor.refresh(); // Importante: Repintar CodeMirror cuando su caja cambia de tamaño
    }
});

document.addEventListener('mouseup', () => {
    if (isDragging) {
        isDragging = false;
        document.body.style.cursor = 'default';
        previewFrame.style.pointerEvents = 'auto';
        editor.refresh();
    }
});

console.log(">> Raven Dreamweaver Profesional [CodeMirror] inicializado.");
