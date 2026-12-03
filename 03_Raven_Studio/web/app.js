const draggables = document.querySelectorAll('.widget-item');
const canvasBoard = document.getElementById('canvasBoard');
const dropHint = document.getElementById('dropHint');
const clearBtn = document.getElementById('clearBtn');

let draggedType = null;
let zIndexCounter = 100;

// Setup toolbox items
draggables.forEach(draggable => {
    draggable.addEventListener('dragstart', (e) => {
        draggedType = draggable.getAttribute('data-type');
        e.dataTransfer.setData('text/plain', draggedType);
        // Visual feedback
        draggable.style.opacity = '0.5';
    });

    draggable.addEventListener('dragend', () => {
        draggable.style.opacity = '1';
    });
});

// Setup Canvas Dropzone
canvasBoard.addEventListener('dragover', (e) => {
    e.preventDefault();
    canvasBoard.style.background = 'rgba(0, 229, 255, 0.05)';
});

canvasBoard.addEventListener('dragleave', () => {
    canvasBoard.style.background = 'transparent';
});

canvasBoard.addEventListener('drop', (e) => {
    e.preventDefault();
    canvasBoard.style.background = 'transparent';
    
    if (dropHint) dropHint.style.display = 'none';

    // Check if it's a new widget from toolbox
    const type = e.dataTransfer.getData('text/plain');
    if (type) {
        // Obtenemos coordenadas relativas al board
        const rect = canvasBoard.getBoundingClientRect();
        const x = e.clientX - rect.left;
        const y = e.clientY - rect.top;
        
        createModule(type, x, y);
    }
});

// Clear Button
clearBtn.addEventListener('click', () => {
    const modules = document.querySelectorAll('.dropped-module');
    modules.forEach(m => m.remove());
    dropHint.style.display = 'block';
});

// Function to generate the HTML for each widget type
function createModule(type, x, y) {
    const el = document.createElement('div');
    el.classList.add('dropped-module');
    el.style.left = `${x}px`;
    el.style.top = `${y}px`;
    el.style.zIndex = zIndexCounter++;

    let headerIcon = '';
    let title = '';
    let content = '';

    if (type === 'chart') {
        headerIcon = '📈'; title = 'ELO Progression';
        content = `
            <div class="module-content chart">
                <div class="bar" style="height: 30%"></div>
                <div class="bar" style="height: 50%"></div>
                <div class="bar" style="height: 40%"></div>
                <div class="bar" style="height: 80%"></div>
                <div class="bar" style="height: 100%"></div>
            </div>`;
    } else if (type === 'vitals') {
        headerIcon = '🫀'; title = 'System Vitals (Live)';
        content = `
            <div class="module-content vitals">
                <div>Memory Usage: <span>1.8 GB</span></div>
                <div>Synaptic Density: <span>3.5 Ω</span></div>
                <div>CPU Cores Active: <span>2 / 16</span></div>
                <div>LMSYS Rank Eval: <span>1325</span></div>
            </div>`;
    } else if (type === 'chat') {
        headerIcon = '💬'; title = 'Raven CLI';
        content = `
            <div class="module-content chat">
                <textarea placeholder="Ingresa comando..."></textarea>
                <button>Ejecutar</button>
            </div>`;
    } else {
        headerIcon = '📦'; title = type.toUpperCase();
        content = `<div class="module-content"><p>Empty Node</p></div>`;
    }

    el.innerHTML = `
        <div class="module-header">
            <h4><span class="icon">${headerIcon}</span> ${title}</h4>
            <button class="btn-close">×</button>
        </div>
        ${content}
    `;

    // Make the new module draggable within the canvas
    makeMovable(el);

    // Close button logic
    const closeBtn = el.querySelector('.btn-close');
    closeBtn.addEventListener('click', () => {
        el.remove();
        if(document.querySelectorAll('.dropped-module').length === 0) {
            dropHint.style.display = 'block';
        }
    });

    canvasBoard.appendChild(el);
}

// Logic to move modules around the canvas freely
function makeMovable(element) {
    let pos1 = 0, pos2 = 0, pos3 = 0, pos4 = 0;
    const header = element.querySelector('.module-header');
    
    header.onmousedown = dragMouseDown;

    function dragMouseDown(e) {
        e.preventDefault();
        element.style.zIndex = zIndexCounter++; // Bring to front
        pos3 = e.clientX;
        pos4 = e.clientY;
        document.onmouseup = closeDragElement;
        document.onmousemove = elementDrag;
    }

    function elementDrag(e) {
        e.preventDefault();
        pos1 = pos3 - e.clientX;
        pos2 = pos4 - e.clientY;
        pos3 = e.clientX;
        pos4 = e.clientY;
        element.style.top = (element.offsetTop - pos2) + "px";
        element.style.left = (element.offsetLeft - pos1) + "px";
    }

    function closeDragElement() {
        document.onmouseup = null;
        document.onmousemove = null;
    }
}
