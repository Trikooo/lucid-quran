import { useRef, useState } from 'react';
import { motion, useMotionValue, useSpring, useTransform } from 'framer-motion';

export default function TiltStage({ src, alt }) {
  const containerRef = useRef(null);
  const mouseX = useMotionValue(0.5);
  const mouseY = useMotionValue(0.5);
  const [glare, setGlare] = useState({ x: 50, y: 30, opacity: 0 });

  const springConfig = { stiffness: 170, damping: 24, mass: 0.6 };
  const smoothX = useSpring(mouseX, springConfig);
  const smoothY = useSpring(mouseY, springConfig);

  const rotateX = useTransform(smoothY, [0, 1], [4.5, -4.5]);
  const rotateY = useTransform(smoothX, [0, 1], [-5.5, 5.5]);

  const handleMouseMove = (e) => {
    if (!containerRef.current) return;
    const rect = containerRef.current.getBoundingClientRect();
    const nx = Math.max(0, Math.min(1, (e.clientX - rect.left) / rect.width));
    const ny = Math.max(0, Math.min(1, (e.clientY - rect.top) / rect.height));
    mouseX.set(nx);
    mouseY.set(ny);
    setGlare({ x: nx * 100, y: ny * 100, opacity: 1 });
  };

  const handleMouseLeave = () => {
    mouseX.set(0.5);
    mouseY.set(0.5);
    setGlare((prev) => ({ ...prev, opacity: 0 }));
  };

  return (
    <div
      ref={containerRef}
      onMouseMove={handleMouseMove}
      onMouseLeave={handleMouseLeave}
      className="relative mx-auto w-full max-w-[1140px]"
      style={{ perspective: 1400 }}
    >
      <motion.div
        style={{ rotateX, rotateY }}
        className="relative rounded-2xl border border-[#2c3040] bg-[#14161d] p-1.5 shadow-[0_32px_90px_rgba(0,0,0,0.68),0_0_0_1px_rgba(212,168,83,0.08)]"
      >
        <div className="relative overflow-hidden rounded-xl bg-[#0c0d11]">
          <img
            src={src}
            alt={alt}
            className="block h-auto w-full select-none object-cover"
            loading="eager"
          />
          <div
            aria-hidden="true"
            className="pointer-events-none absolute inset-0"
            style={{
              opacity: glare.opacity,
              transition: 'opacity 240ms cubic-bezier(0.22, 1, 0.36, 1)',
              background: `radial-gradient(640px circle at ${glare.x}% ${glare.y}%, rgba(255, 245, 220, 0.09), transparent 62%)`,
            }}
          />
        </div>
      </motion.div>
    </div>
  );
}
